// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DolphinSwitch/FrameGeneration.h"
#include "DolphinSwitch/Deko3DName.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>

#include <sys/stat.h>
#include <unistd.h>

#include <lsfg/common/cache_format.hpp>
#include <lsfg/dll.hpp>

#include "Common/Config/Config.h"
#include "Common/FileUtil.h"
#include "Common/IOFile.h"
#include "Core/Config/GraphicsSettings.h"
#include "Core/Config/MainSettings.h"
#ifdef HAS_VULKAN
#include "VideoBackends/Vulkan/LSFGControl.h"
#endif

namespace DolphinSwitch::FrameGeneration
{
namespace
{
std::atomic_bool s_deko_prepared{false};
std::atomic_bool s_available{false};
std::atomic_bool s_preparing{false};
std::atomic_bool s_enabled{false};
std::atomic_bool s_passthrough{false};
std::atomic_bool s_high_refresh{false};
std::atomic_bool s_session_reset{false};
std::atomic_bool s_next_present_unique{true};
std::atomic<std::uint32_t> s_generated_count{0};
std::atomic<std::uint32_t> s_speed_control_state{0};

std::atomic<std::uint8_t> s_mode{static_cast<std::uint8_t>(SwitchLSFGMode::Adaptive)};
std::atomic<std::uint32_t> s_multiplier{2};
std::atomic<std::uint32_t> s_target_fps{0};
#ifdef __SWITCH2__
std::atomic<float> s_flow_scale{0.5f};
#else
std::atomic<float> s_flow_scale{0.25f};
#endif
std::atomic_bool s_performance{true};
std::atomic_bool s_lsfg4{false};
std::atomic_bool s_high_refresh_opt{false};
std::atomic_bool s_fp16{false};

std::atomic_bool s_mako_scaler{false};
std::atomic<std::uint32_t> s_mako_sharpness{50};
std::atomic_bool s_mako_smaa{false};
std::atomic_bool s_deko_fifo_pacing{false};

std::mutex s_mutex;
std::string s_status = "Disabled in the launcher";

bool IsDekoBackend()
{
  return Config::Get(Config::MAIN_GFX_BACKEND) == "Deko3D";
}

float QuantizeFlowScale(float configured)
{
  return configured > 0.75f ? 1.0f : configured > 0.375f ? 0.5f : 0.25f;
}

SwitchLSFGMode ParseMode(const std::string& mode_str)
{
  return mode_str == "fixed" ? SwitchLSFGMode::Fixed : SwitchLSFGMode::Adaptive;
}
}  // namespace

const char* GetDllPath()
{
  return File::IsFile(SHARED_DLL_PATH) ? SHARED_DLL_PATH : DLL_PATH;
}

bool IsDllInstalled()
{
  return File::IsFile(SHARED_DLL_PATH) || File::IsFile(DLL_PATH);
}

bool DllHasFp16()
{
  return lsfg::dll_has_half_precision(GetDllPath());
}

void ShareDll()
{
  if (File::Exists(SHARED_DLL_PATH) || !File::IsFile(DLL_PATH))
    return;
  ::mkdir("sdmc:/config", 0777);
  ::mkdir("sdmc:/config/lsfg", 0777);
  if (std::rename(DLL_PATH, SHARED_DLL_PATH) == 0)
    ::rmdir("sdmc:/switch/dolphin/lsfg");
}

bool AreDekoShadersPrepared()
{
  for (const char* mode : {"Performance", "Quality"})
  {
#ifdef __SWITCH2__
    // (DKFrameGenerationShaders.cpp)
    File::IOFile manifest(std::string("sdmc:/switch/dolphin/lsfg/Cache-nx2/") + mode +
                              "/manifest.bin",
                          "rb");
#else
    File::IOFile manifest(std::string("sdmc:/switch/dolphin/lsfg/Cache/") + mode + "/manifest.bin",
                          "rb");
#endif
    lsfg::cache::ManifestHeader header{};
    if (!manifest || !manifest.ReadBytes(&header, sizeof(header)) ||
        !lsfg::succeeded(lsfg::cache::validate(header)) ||
        header.backend_abi_version != lsfg::cache::backend_abi_version)
    {
      return false;
    }
  }
  return true;
}

void ReloadRuntimeSettings()
{
  s_mako_scaler.store(Config::Get(Config::GFX_MAKO_SCALER), std::memory_order_release);
  s_mako_sharpness.store(
      static_cast<std::uint32_t>(std::clamp(Config::Get(Config::GFX_MAKO_SHARPNESS), 0, 100)),
      std::memory_order_release);
  s_mako_smaa.store(Config::Get(Config::GFX_MAKO_SMAA), std::memory_order_release);

  s_flow_scale.store(QuantizeFlowScale(Config::Get(Config::GFX_LSFG_FLOW_SCALE)),
                     std::memory_order_release);
  s_performance.store(Config::Get(Config::GFX_LSFG_PERFORMANCE_MODE), std::memory_order_release);
  s_lsfg4.store(Config::Get(Config::GFX_LSFG_MODEL) == 4, std::memory_order_release);
  s_mode.store(static_cast<std::uint8_t>(ParseMode(Config::Get(Config::GFX_LSFG_MODE))),
               std::memory_order_release);
  s_multiplier.store(
      static_cast<std::uint32_t>(std::clamp(Config::Get(Config::GFX_LSFG_MULTIPLIER), 2, 4)),
      std::memory_order_release);

  const int configured_target = Config::Get(Config::GFX_LSFG_TARGET_FPS);
#ifdef __SWITCH2__
  s_high_refresh_opt.store(Config::Get(Config::GFX_LSFG_120HZ_OUTPUT), std::memory_order_release);
  s_fp16.store(Config::Get(Config::GFX_LSFG_FP16), std::memory_order_release);
  const std::uint32_t target_fps =
      configured_target <= 0 ? 0u : static_cast<std::uint32_t>(std::clamp(configured_target, 40, 120));
#else
  s_high_refresh_opt.store(false, std::memory_order_release);
  // Switch 1 (Maxwell SM 53): neither Deko3D (uam) nor Vulkan (mesa-nx NVK) supports native FP16.
  s_fp16.store(false, std::memory_order_release);
  const std::uint32_t target_fps =
      configured_target <= 0 ? 0u : static_cast<std::uint32_t>(std::clamp(configured_target, 40, 60));
#endif
  s_target_fps.store(target_fps, std::memory_order_release);
}

RuntimeSettings GetRuntimeSettings()
{
  RuntimeSettings out;
  out.mode = static_cast<SwitchLSFGMode>(s_mode.load(std::memory_order_acquire));
  out.multiplier = s_multiplier.load(std::memory_order_acquire);
  out.target_fps = s_target_fps.load(std::memory_order_acquire);
  out.flow_scale = s_flow_scale.load(std::memory_order_acquire);
  out.performance = s_performance.load(std::memory_order_acquire);
  out.lsfg4 = s_lsfg4.load(std::memory_order_acquire);
  out.high_refresh = s_high_refresh_opt.load(std::memory_order_acquire);
#ifdef __SWITCH2__
  out.fp16 = s_fp16.load(std::memory_order_acquire);
#else
  out.fp16 = false;
#endif
  return out;
}

MakoPostConfig GetMakoPostConfig()
{
  MakoPostConfig out;
  out.scaler_enabled = s_mako_scaler.load(std::memory_order_acquire);
  out.scaler_sharpness = s_mako_sharpness.load(std::memory_order_acquire);
  out.smaa_enabled = s_mako_smaa.load(std::memory_order_acquire);
  return out;
}

SwitchLSFGMode GetMode()
{
  return static_cast<SwitchLSFGMode>(s_mode.load(std::memory_order_acquire));
}

std::uint32_t GetMultiplier()
{
  return s_multiplier.load(std::memory_order_acquire);
}

std::uint32_t GetTargetFps()
{
  return s_target_fps.load(std::memory_order_acquire);
}

bool WantsFp16()
{
#ifdef __SWITCH2__
  return Config::Get(Config::GFX_LSFG_ENABLED) && Config::Get(Config::GFX_LSFG_FP16);
#else
  return false;
#endif
}

bool IsPrepared()
{
  if (IsDekoBackend())
    return s_deko_prepared.load(std::memory_order_acquire);
#ifdef HAS_VULKAN
  if (Config::Get(Config::MAIN_GFX_BACKEND) == "Vulkan")
    return Vulkan::LSFG::IsPrepared();
#endif
  return false;
}

bool IsAvailable()
{
  if (IsDekoBackend())
    return s_available.load(std::memory_order_acquire);
#ifdef HAS_VULKAN
  if (Config::Get(Config::MAIN_GFX_BACKEND) == "Vulkan")
    return Vulkan::LSFG::IsAvailable();
#endif
  return false;
}

bool IsPreparing()
{
  if (IsDekoBackend())
    return s_preparing.load(std::memory_order_acquire);
  return false;
}

bool IsEnabled()
{
  if (IsDekoBackend())
    return s_enabled.load(std::memory_order_acquire);
#ifdef HAS_VULKAN
  if (Config::Get(Config::MAIN_GFX_BACKEND) == "Vulkan")
    return Vulkan::LSFG::IsEnabled();
#endif
  return false;
}

bool IsHighFPSPassthrough()
{
  if (IsDekoBackend())
    return s_passthrough.load(std::memory_order_acquire);
#ifdef HAS_VULKAN
  if (Config::Get(Config::MAIN_GFX_BACKEND) == "Vulkan")
    return Vulkan::LSFG::IsHighFPSPassthrough();
#endif
  return false;
}

// The docked 120 Hz output is for a 50/60 FPS game: asked once the game shows that rate (passed
// through at 60 Hz or smoothed source FPS >= 44) while frame generation runs with the option on,
// then kept until frame generation stops, so a game that slows down for a while does not switch the
// TV back and forth. A 30 FPS game stays at the TV's resolution and 60 Hz.
bool WantsHighRefresh()
{
#ifndef __SWITCH2__
  return false;
#else
  if (!s_high_refresh_opt.load(std::memory_order_acquire) || !IsEnabled())
  {
    s_high_refresh.store(false, std::memory_order_relaxed);
    return false;
  }
  if (IsHighFPSPassthrough())
    s_high_refresh.store(true, std::memory_order_relaxed);
  return s_high_refresh.load(std::memory_order_relaxed);
#endif
}

void ReportSmoothedSourceFps(float fps)
{
#ifdef __SWITCH2__
  if (s_high_refresh_opt.load(std::memory_order_acquire) && IsEnabled() && fps >= 44.0f)
    s_high_refresh.store(true, std::memory_order_relaxed);
#else
  (void)fps;
#endif
}

bool RequestEnabled(bool enabled)
{
  if (IsDekoBackend())
  {
    std::lock_guard lock{s_mutex};
    if (enabled && !s_available.load(std::memory_order_acquire))
      return false;
    s_enabled.store(enabled, std::memory_order_release);
    s_passthrough.store(false, std::memory_order_release);
    s_session_reset.store(true, std::memory_order_release);
    if (!enabled)
      s_high_refresh.store(false, std::memory_order_release);
    s_status = enabled ? "Frame generation On" : "Available; currently Off";
    return true;
  }
#ifdef HAS_VULKAN
  if (Config::Get(Config::MAIN_GFX_BACKEND) == "Vulkan")
    return Vulkan::LSFG::RequestEnabled(enabled);
#endif
  return false;
}

std::string GetStatus()
{
  if (IsDekoBackend())
  {
    std::lock_guard lock{s_mutex};
    return s_status;
  }
#ifdef HAS_VULKAN
  if (Config::Get(Config::MAIN_GFX_BACKEND) == "Vulkan")
    return Vulkan::LSFG::GetStatus();
#endif
  return "Frame generation requires Vulkan or " DEKO3D_DISPLAY_NAME;
}

bool ConsumeSessionReset()
{
  return s_session_reset.exchange(false, std::memory_order_acq_rel);
}

std::uint32_t GetSpeedControlState()
{
  const float speed = Config::Get(Config::MAIN_EMULATION_SPEED);
  const bool fast_forward = (speed <= 0.0f) || (speed > 1.05f);
  std::uint32_t state = s_speed_control_state.load(std::memory_order_relaxed);
  while (((state & 1u) != 0u) != fast_forward)
  {
    const std::uint32_t next = ((state + 2u) & ~1u) | (fast_forward ? 1u : 0u);
    if (s_speed_control_state.compare_exchange_weak(state, next, std::memory_order_release,
                                                    std::memory_order_relaxed))
    {
      return next;
    }
  }
  return state;
}

void SetNextPresentIsUnique(bool is_unique)
{
  s_next_present_unique.store(is_unique, std::memory_order_release);
}

bool ConsumeNextPresentIsUnique()
{
  return s_next_present_unique.exchange(true, std::memory_order_acq_rel);
}

void AddGeneratedCount(std::uint32_t count)
{
  if (count != 0u)
    s_generated_count.fetch_add(count, std::memory_order_acq_rel);
}

std::uint32_t TakeGeneratedCount()
{
  return s_generated_count.exchange(0u, std::memory_order_acq_rel);
}

void BeginDekoSession()
{
  ReloadRuntimeSettings();
  std::lock_guard lock{s_mutex};
  s_enabled.store(false, std::memory_order_release);
  s_passthrough.store(false, std::memory_order_release);
  s_preparing.store(false, std::memory_order_release);
  s_deko_fifo_pacing.store(false, std::memory_order_release);
  s_high_refresh.store(false, std::memory_order_release);
  s_session_reset.store(true, std::memory_order_release);
  s_generated_count.store(0u, std::memory_order_release);
  s_next_present_unique.store(true, std::memory_order_release);
  const bool prepared = AreDekoShadersPrepared() || IsDllInstalled();
  const bool enabled_in_launcher = Config::Get(Config::GFX_LSFG_ENABLED);
  const bool available = enabled_in_launcher && prepared;
  s_deko_prepared.store(available, std::memory_order_release);
  s_available.store(available, std::memory_order_release);
  s_status = available             ? "Available; currently Off" :
             !enabled_in_launcher  ? "Disabled in the launcher" :
             !IsDllInstalled()     ? "Lossless.dll is missing" :
                                     DEKO3D_DISPLAY_NAME " LSFG shaders could not be loaded";
}

void EndDekoSession()
{
  std::lock_guard lock{s_mutex};
  s_deko_prepared.store(false, std::memory_order_release);
  s_available.store(false, std::memory_order_release);
  s_preparing.store(false, std::memory_order_release);
  s_deko_fifo_pacing.store(false, std::memory_order_release);
  s_enabled.store(false, std::memory_order_release);
  s_passthrough.store(false, std::memory_order_release);
  s_high_refresh.store(false, std::memory_order_release);
  s_generated_count.store(0u, std::memory_order_release);
  s_status = "Disabled in the launcher";
}

void SetDekoHighFPSPassthrough(bool passthrough)
{
  s_passthrough.store(s_enabled.load(std::memory_order_acquire) && passthrough,
                      std::memory_order_release);
}

void SetDekoPreparing(bool preparing)
{
  s_preparing.store(s_enabled.load(std::memory_order_acquire) && preparing,
                    std::memory_order_release);
}

void SetDekoFifoPacingActive(bool active)
{
  s_deko_fifo_pacing.store(active, std::memory_order_release);
}

bool IsDekoFifoPacingActive()
{
  return s_deko_fifo_pacing.load(std::memory_order_acquire);
}

void DisableDekoSession(const std::string& reason)
{
  std::lock_guard lock{s_mutex};
  s_available.store(false, std::memory_order_release);
  s_preparing.store(false, std::memory_order_release);
  s_deko_fifo_pacing.store(false, std::memory_order_release);
  s_enabled.store(false, std::memory_order_release);
  s_passthrough.store(false, std::memory_order_release);
  s_high_refresh.store(false, std::memory_order_release);
  s_status = reason;
}
}  // namespace DolphinSwitch::FrameGeneration
