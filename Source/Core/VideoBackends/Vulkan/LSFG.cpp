// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later
// Unified onto SwitchLSFGScheduler (MAKO-derived pacing) and multi-frame lsfg_bridge.

#include "VideoBackends/Vulkan/LSFG.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <utility>
#include <vector>

#include "Common/Logging/Log.h"
#include "Common/SwitchLSFGScheduler.h"
#include "Core/Config/GraphicsSettings.h"
#include "DolphinSwitch/FrameGeneration.h"
#include "DolphinSwitch/RuntimeOverlay.h"

#include "VideoBackends/Vulkan/VulkanContext.h"

#include "lsfg_bridge.h"

#ifdef __SWITCH2__
#include "Common/nx2_platform.h"
#endif

namespace Vulkan::LSFG
{
namespace
{
#ifdef __SWITCH2__
constexpr const char* PIPELINE_CACHE_PATH = "/switch/dolphin/Cache/lsfg-vk-pipeline-cache-nx2.bin";
#else
constexpr const char* PIPELINE_CACHE_PATH = "/switch/dolphin/Cache/lsfg-vk-pipeline-cache.bin";
#endif

struct SessionState
{
  std::mutex mutex;
  std::atomic_bool prepared{false};
  std::atomic_bool available{false};
  std::atomic_bool enabled{false};
  std::atomic_bool high_rate_passthrough{false};
  std::atomic_bool device_fp16_enabled{false};

  bool initialization_attempted = false;
  std::string status = "Disabled in the launcher";

  VkSwapchainKHR swapchain = VK_NULL_HANDLE;
  VkExtent2D extent{};
  std::vector<VkImage> images;
  LsfgNxRuntime* runtime = nullptr;

  std::uint32_t runtime_capacity = 0;
  float runtime_flow_scale = 0.0f;
  bool runtime_performance = true;
  bool runtime_lsfg4 = false;
  bool runtime_fp16 = false;
  bool generated_last = false;
  bool pending_reset = false;

  SwitchLSFGScheduler scheduler;
};

SessionState s_state;

void DestroyRuntimeLocked()
{
  if (!s_state.runtime)
    return;

  lsfg_nx_destroy(s_state.runtime);
  s_state.runtime = nullptr;
  s_state.runtime_capacity = 0;
  s_state.generated_last = false;
}

void DisableSessionLocked(const char* reason)
{
  DestroyRuntimeLocked();
  s_state.enabled.store(false, std::memory_order_release);
  s_state.available.store(false, std::memory_order_release);
  s_state.prepared.store(false, std::memory_order_release);
  s_state.high_rate_passthrough.store(false, std::memory_order_release);
  s_state.initialization_attempted = false;
  s_state.pending_reset = false;
  s_state.scheduler.Reset();
  s_state.status = reason && *reason ? reason : "Frame generation is unavailable";
}

VkResult PresentNormally(VkQueue queue, const VkPresentInfoKHR& present_info)
{
  return vkQueuePresentKHR(queue, &present_info);
}

double MonotonicSec()
{
  const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count();
  return static_cast<double>(ns) * 1e-9;
}

std::uint32_t CurrentDisplayRefreshHz()
{
#ifdef __SWITCH2__
  return static_cast<std::uint32_t>(std::max(60, nx2DisplayRefreshRate()));
#else
  return 60u;
#endif
}

bool TryCreateRuntimeLocked(VkQueue queue,
                            const DolphinSwitch::FrameGeneration::RuntimeSettings& settings,
                            std::uint32_t capacity)
{
#ifdef __SWITCH2__
  const bool allow_fp16 =
      settings.fp16 && s_state.device_fp16_enabled.load(std::memory_order_acquire);
#else
  const bool allow_fp16 = false;
#endif

  if (s_state.runtime &&
      (s_state.runtime_capacity != capacity || s_state.runtime_flow_scale != settings.flow_scale ||
       s_state.runtime_performance != settings.performance ||
       s_state.runtime_lsfg4 != settings.lsfg4 || s_state.runtime_fp16 != allow_fp16))
  {
    DestroyRuntimeLocked();
    s_state.initialization_attempted = false;
  }

  if (s_state.runtime)
    return true;

  if (s_state.initialization_attempted || !g_vulkan_context || s_state.images.size() < 3)
    return false;

  s_state.initialization_attempted = true;
  const LsfgNxCreateInfo create_info{
      .instance = g_vulkan_context->GetVulkanInstance(),
      .physical_device = g_vulkan_context->GetPhysicalDevice(),
      .device = g_vulkan_context->GetDevice(),
      .queue = queue,
      .queue_family_index = g_vulkan_context->GetPresentQueueFamilyIndex(),
      .get_instance_proc_addr = vkGetInstanceProcAddr,
      .swapchain = s_state.swapchain,
      .extent = s_state.extent,
      .swapchain_images = s_state.images.data(),
      .swapchain_image_count = static_cast<u32>(s_state.images.size()),
      .shader_dll_path = DolphinSwitch::FrameGeneration::GetDllPath(),
      .pipeline_cache_path = PIPELINE_CACHE_PATH,
      .flow_scale = settings.flow_scale,
      .performance_mode = settings.performance,
      .max_generated_frames = capacity,
      .allow_fp16 = allow_fp16,
      .allow_lsfg4 = settings.lsfg4,
  };
  s_state.runtime = lsfg_nx_create(&create_info);
  if (!s_state.runtime)
  {
    ERROR_LOG_FMT(VIDEO, "LSFG [VK]: initialization failed at {}x{}", s_state.extent.width,
                  s_state.extent.height);
    return false;
  }

  s_state.runtime_capacity = capacity;
  s_state.runtime_flow_scale = settings.flow_scale;
  s_state.runtime_performance = settings.performance;
  s_state.runtime_lsfg4 = settings.lsfg4;
  s_state.runtime_fp16 = allow_fp16;
  INFO_LOG_FMT(VIDEO, "LSFG [VK]: ready at {}x{} (cap {}x, flow {}, {}, {})", s_state.extent.width,
               s_state.extent.height, capacity + 1u, settings.flow_scale,
               settings.performance ? "performance" : "quality", allow_fp16 ? "fp16" : "fp32");
  return true;
}
}  // namespace

bool IsDllInstalled()
{
  std::FILE* file = std::fopen(DolphinSwitch::FrameGeneration::GetDllPath(), "rb");
  if (!file)
    return false;
  std::fclose(file);
  return true;
}

void BeginSession()
{
  DolphinSwitch::FrameGeneration::ReloadRuntimeSettings();
  std::lock_guard lock{s_state.mutex};

  DestroyRuntimeLocked();
  s_state.prepared.store(false, std::memory_order_release);
  s_state.available.store(false, std::memory_order_release);
  s_state.enabled.store(false, std::memory_order_release);
  s_state.high_rate_passthrough.store(false, std::memory_order_release);
  s_state.device_fp16_enabled.store(false, std::memory_order_release);
  s_state.initialization_attempted = false;
  s_state.pending_reset = false;
  s_state.swapchain = VK_NULL_HANDLE;
  s_state.extent = {};
  s_state.images.clear();
  s_state.scheduler.Reset();
  (void)DolphinSwitch::FrameGeneration::TakeGeneratedCount();
  DolphinSwitch::FrameGeneration::SetNextPresentIsUnique(true);

  const bool requested = Config::Get(Config::GFX_LSFG_ENABLED);
  const bool dll_installed = IsDllInstalled();
  if (!requested)
  {
    s_state.status = "Disabled in the launcher";
    return;
  }
  if (!dll_installed)
  {
    s_state.status = "Lossless.dll is missing";
    return;
  }

  s_state.prepared.store(true, std::memory_order_release);
  s_state.status = "Prepared; enable it from the in-game quick menu";
}

void EndSession()
{
  std::lock_guard lock{s_state.mutex};
  DestroyRuntimeLocked();
  s_state.enabled.store(false, std::memory_order_release);
  s_state.available.store(false, std::memory_order_release);
  s_state.prepared.store(false, std::memory_order_release);
  s_state.high_rate_passthrough.store(false, std::memory_order_release);
  s_state.device_fp16_enabled.store(false, std::memory_order_release);
  s_state.initialization_attempted = false;
  s_state.pending_reset = false;
  s_state.swapchain = VK_NULL_HANDLE;
  s_state.extent = {};
  s_state.images.clear();
  s_state.scheduler.Reset();
  (void)DolphinSwitch::FrameGeneration::TakeGeneratedCount();
  s_state.status = "Disabled in the launcher";
}

bool IsSessionPrepared()
{
  return s_state.prepared.load(std::memory_order_acquire);
}

bool IsPrepared()
{
  return s_state.prepared.load(std::memory_order_acquire);
}

void DisableSession(const char* reason)
{
  std::lock_guard lock{s_state.mutex};
  DisableSessionLocked(reason);
}

void SetDeviceFp16Enabled(bool enabled)
{
#ifdef __SWITCH2__
  s_state.device_fp16_enabled.store(enabled, std::memory_order_release);
#else
  (void)enabled;
  s_state.device_fp16_enabled.store(false, std::memory_order_release);
#endif
}

bool IsDeviceFp16Enabled()
{
#ifdef __SWITCH2__
  return s_state.device_fp16_enabled.load(std::memory_order_acquire);
#else
  return false;
#endif
}

bool RegisterSwapChain(VkSwapchainKHR swapchain, VkExtent2D extent,
                       std::span<const VkImage> images)
{
  std::lock_guard lock{s_state.mutex};
  DestroyRuntimeLocked();
  s_state.initialization_attempted = false;
  s_state.available.store(false, std::memory_order_release);
  s_state.high_rate_passthrough.store(false, std::memory_order_release);
  s_state.swapchain = VK_NULL_HANDLE;
  s_state.images.clear();
  s_state.scheduler.Reset();

  if (!s_state.prepared.load(std::memory_order_acquire))
    return false;
  if (!g_vulkan_context || swapchain == VK_NULL_HANDLE || extent.width == 0 ||
      extent.height == 0 || images.size() < 3)
  {
    DisableSessionLocked("The Vulkan swapchain is not compatible with LSFG");
    return false;
  }
  if (g_vulkan_context->GetGraphicsQueue() != g_vulkan_context->GetPresentQueue() ||
      g_vulkan_context->GetGraphicsQueueFamilyIndex() !=
          g_vulkan_context->GetPresentQueueFamilyIndex())
  {
    DisableSessionLocked("Separate graphics and present queues are unsupported by LSFG");
    return false;
  }

  s_state.swapchain = swapchain;
  s_state.extent = extent;
  s_state.images.assign(images.begin(), images.end());
  s_state.pending_reset = true;
  s_state.available.store(true, std::memory_order_release);
  s_state.status = s_state.enabled.load(std::memory_order_acquire) ?
                       "Available; frame generation will resume" :
                       "Available; currently Off";
  return true;
}

void UnregisterSwapChain()
{
  std::lock_guard lock{s_state.mutex};
  DestroyRuntimeLocked();
  s_state.available.store(false, std::memory_order_release);
  s_state.high_rate_passthrough.store(false, std::memory_order_release);
  s_state.initialization_attempted = false;
  s_state.swapchain = VK_NULL_HANDLE;
  s_state.extent = {};
  s_state.images.clear();
  s_state.scheduler.Reset();
  if (s_state.prepared.load(std::memory_order_acquire))
    s_state.status = "Waiting for the Vulkan swapchain";
}

VkResult Present(VkQueue queue, const VkPresentInfoKHR& present_info)
{
  std::lock_guard lock{s_state.mutex};

  const bool new_real_frame = DolphinSwitch::FrameGeneration::ConsumeNextPresentIsUnique();
  const bool enabled = s_state.enabled.load(std::memory_order_acquire);
  const bool compatible = s_state.available.load(std::memory_order_acquire) &&
                          present_info.swapchainCount == 1 && present_info.pSwapchains &&
                          present_info.pSwapchains[0] == s_state.swapchain;
  const bool generated_last = std::exchange(s_state.generated_last, false);
  const bool reset_session =
      std::exchange(s_state.pending_reset, false) || DolphinSwitch::FrameGeneration::ConsumeSessionReset();

  if (reset_session)
    s_state.scheduler.Reset();

  if (!compatible)
  {
    if (!enabled && s_state.runtime)
    {
      DestroyRuntimeLocked();
      s_state.initialization_attempted = false;
    }
    s_state.high_rate_passthrough.store(false, std::memory_order_release);
    return PresentNormally(queue, present_info);
  }

  const auto settings = DolphinSwitch::FrameGeneration::GetRuntimeSettings();
  const SwitchLSFGSchedulerConfig sched_cfg{
      .mode = settings.mode,
      .multiplier = settings.multiplier,
      .targetFps = settings.target_fps,
      .displayRefreshHz = CurrentDisplayRefreshHz(),
  };
  s_state.scheduler.Configure(sched_cfg);

  const std::uint32_t speed_state = DolphinSwitch::FrameGeneration::GetSpeedControlState();
  const bool fast_forward = (speed_state & 1u) != 0u;
  const bool overlay_visible = DolphinSwitch::RuntimeOverlay::IsVisible();
  const bool active = enabled && !overlay_visible && !fast_forward;

  const double now_sec = MonotonicSec();
  const SwitchLSFGFramePlan plan =
      s_state.scheduler.Evaluate(now_sec, active, new_real_frame, speed_state, reset_session);

  if (active && plan.smoothedSourceFps > 0.0f)
    DolphinSwitch::FrameGeneration::ReportSmoothedSourceFps(plan.smoothedSourceFps);

  if (!active)
  {
    s_state.high_rate_passthrough.store(false, std::memory_order_release);
    if (!enabled && s_state.runtime)
    {
      DestroyRuntimeLocked();
      s_state.initialization_attempted = false;
      if (s_state.available.load(std::memory_order_acquire))
        s_state.status = "Available; currently Off";
    }
    else if (enabled && overlay_visible)
    {
      s_state.status = "Frame generation paused (menu open)";
    }
    return PresentNormally(queue, present_info);
  }

  s_state.high_rate_passthrough.store(plan.highRatePassthrough, std::memory_order_release);

  if (plan.highRatePassthrough && !plan.updateHistory)
  {
    s_state.status = "Native rate passthrough";
    return PresentNormally(queue, present_info);
  }

  if (!plan.updateHistory)
  {
    return PresentNormally(queue, present_info);
  }

  const std::uint32_t capacity = SwitchLSFGScheduler::RequiredGeneratedCapacity(sched_cfg);
  const bool fresh_runtime = (s_state.runtime == nullptr);
  if (!TryCreateRuntimeLocked(queue, settings, capacity))
  {
    s_state.enabled.store(false, std::memory_order_release);
    s_state.available.store(false, std::memory_order_release);
    s_state.high_rate_passthrough.store(false, std::memory_order_release);
    s_state.status = "LSFG initialization failed";
    return PresentNormally(queue, present_info);
  }

  if (!fresh_runtime && (!generated_last || plan.resetHistory))
    lsfg_nx_reset_history(s_state.runtime);

  s_state.status = plan.highRatePassthrough ? "Native rate passthrough" : "Frame generation On";

  VkResult result = VK_ERROR_INITIALIZATION_FAILED;
  std::uint32_t generated_presented = 0;
  const bool presented = lsfg_nx_present(
      s_state.runtime, queue, &present_info, plan.count > 0u ? plan.timestamps.data() : nullptr,
      plan.count, &generated_presented, &result);
  if (!presented)
  {
    s_state.status = "LSFG rejected the active swapchain";
    s_state.enabled.store(false, std::memory_order_release);
    s_state.available.store(false, std::memory_order_release);
    s_state.high_rate_passthrough.store(false, std::memory_order_release);
    DestroyRuntimeLocked();
    return PresentNormally(queue, present_info);
  }

  if (result == VK_ERROR_INITIALIZATION_FAILED)
  {
    s_state.status = "LSFG presentation failed; recreating the swapchain";
    s_state.enabled.store(false, std::memory_order_release);
    s_state.available.store(false, std::memory_order_release);
    s_state.high_rate_passthrough.store(false, std::memory_order_release);
    DestroyRuntimeLocked();
    return VK_ERROR_OUT_OF_DATE_KHR;
  }

  if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR)
  {
    s_state.status = "LSFG presentation failed; recreating the swapchain";
    s_state.enabled.store(false, std::memory_order_release);
    s_state.available.store(false, std::memory_order_release);
    s_state.high_rate_passthrough.store(false, std::memory_order_release);
    DestroyRuntimeLocked();
    return result;
  }

  if (new_real_frame && generated_presented > 0u)
    DolphinSwitch::FrameGeneration::AddGeneratedCount(generated_presented);
  s_state.generated_last = true;
  return result;
}

bool IsAvailable()
{
  return s_state.available.load(std::memory_order_acquire);
}

bool IsEnabled()
{
  return s_state.enabled.load(std::memory_order_acquire);
}

bool IsHighFPSPassthrough()
{
  return s_state.enabled.load(std::memory_order_acquire) &&
         s_state.high_rate_passthrough.load(std::memory_order_acquire);
}

bool RequestEnabled(bool enabled)
{
  std::lock_guard lock{s_state.mutex};
  if (enabled && (!s_state.prepared.load(std::memory_order_acquire) ||
                  !s_state.available.load(std::memory_order_acquire)))
  {
    return false;
  }

  s_state.enabled.store(enabled, std::memory_order_release);
  s_state.high_rate_passthrough.store(false, std::memory_order_release);
  s_state.pending_reset = true;
  if (!enabled)
    (void)DolphinSwitch::FrameGeneration::TakeGeneratedCount();
  s_state.status = enabled ? "Frame generation On" : "Available; currently Off";
  return true;
}

std::string GetStatus()
{
  std::lock_guard lock{s_state.mutex};
  return s_state.status;
}
}  // namespace Vulkan::LSFG
