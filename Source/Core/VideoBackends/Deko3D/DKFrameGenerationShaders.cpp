// Copyright 2026 Dolphin Emulator Project
// Copyright 2026 PalindromicBreadLoaf (palindromicbreadloaf@tuta.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "VideoBackends/Deko3D/DKFrameGenerationShaders.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <mutex>
#include <span>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <lsfg/common/cache_format.hpp>
#include <lsfg/common/cache_store.hpp>
#include <lsfg/common/error.hpp>
#include <lsfg/common/pe_resources.hpp>
#include <lsfg/common/prepare.hpp>
#include <lsfg/common/shader_set.hpp>

#include "Common/CommonPaths.h"
#include "Common/FileUtil.h"
#include "Common/HorizonClocks.h"
#include "Common/IOFile.h"
#include "Common/Logging/Log.h"
#include "DolphinSwitch/FrameGeneration.h"

namespace Deko3D::FrameGeneration
{
namespace
{
struct CacheSlot
{
  bool ready = false;
  bool failed = false;
  PreparedCacheEntry entry;
};

struct PrewarmManager
{
  std::mutex mutex;
  std::array<CacheSlot, 8> slots{};
  std::thread worker;
  std::atomic_bool running{false};
  std::atomic_bool done{false};
  std::atomic_bool cancel{false};
  u32 active_slot = 0;
  bool active_performance = true;
  bool active_fp16 = false;
  bool pending_result_ok = false;
  PreparedCacheEntry pending_result;
};

PrewarmManager s_prewarm;

u32 SlotIndex(bool performance, bool fp16, bool lsfg4)
{
#ifndef __SWITCH2__
  fp16 = false;
#endif
  return (performance ? 1u : 0u) | (fp16 ? 2u : 0u) | (lsfg4 ? 4u : 0u);
}

std::string Describe(lsfg::ErrorCode code)
{
  switch (code)
  {
  case lsfg::ErrorCode::io_error:
    return "The shader cache could not be written to the SD card.";
  case lsfg::ErrorCode::out_of_memory:
    return "There was not enough memory to prepare the shaders.";
  case lsfg::ErrorCode::shader_set_unknown:
  case lsfg::ErrorCode::shader_interface_mismatch:
    return "This Lossless.dll holds a shader set that Dolphin does not know how to read.";
  case lsfg::ErrorCode::shader_compile_failed:
    return "A shader from this Lossless.dll did not compile.";
  default:
    return fmt::format("Preparation failed ({}).", lsfg::error_name(code));
  }
}

std::vector<u8> ReadDll()
{
  File::IOFile file(GetDllPath(), "rb");
  if (!file)
    return {};

  std::vector<u8> bytes(file.GetSize());
  if (bytes.empty() || !file.ReadBytes(bytes.data(), bytes.size()))
    return {};
  return bytes;
}

bool HasUsableManifest(const std::string& directory, lsfg::cache::Precision expected_precision)
{
  const std::string path = directory + DIR_SEP + std::string(lsfg::cache::manifest_name);
  File::IOFile file(path, "rb");
  lsfg::cache::ManifestHeader header;
  if (!file || !file.ReadBytes(&header, sizeof(header)))
    return false;

  return lsfg::succeeded(lsfg::cache::validate(header)) &&
         header.backend_abi_version == lsfg::cache::backend_abi_version &&
         header.shader_precision == static_cast<u32>(expected_precision);
}

// Whether LSFG 4 can run: its shaders are prepared already, or the DLL has them.
bool HasLsfg4(std::vector<u8>& dll_bytes, bool& dll_loaded)
{
  if (HasUsableManifest(GetCacheDirectory(false, false, true), lsfg::cache::Precision::high))
    return true;
  if (!dll_loaded)
  {
    dll_bytes = ReadDll();
    dll_loaded = true;
  }
  return !dll_bytes.empty() && lsfg::shaders::has_lsfg4(dll_bytes);
}

u32 CountModules(std::span<const u8> image, bool performance, bool lsfg4)
{
  lsfg::pe::ResourceTable table;
  lsfg::shaders::ShaderSet set;
  std::vector<lsfg::shaders::ModuleRequest> requests;
  if (!lsfg::succeeded(lsfg::pe::enumerate_resources(image, table)) ||
      !lsfg::succeeded(lsfg4 ? lsfg::shaders::required_lsfg4_modules(image, table.resources, set,
                                                                     requests) :
                               lsfg::shaders::identify(image, table.resources, set)) ||
      (!lsfg4 && !lsfg::succeeded(lsfg::shaders::required_modules(
                     set, lsfg::shaders::Precision::high, performance, requests))))
  {
    return 0;
  }
  return static_cast<u32>(requests.size());
}

std::string PrepareSet(std::span<const u8> image, bool performance, bool fp16, bool lsfg4,
                       u32 compiled_before, u32 total, const PrepareProgress& progress,
                       std::shared_ptr<lsfg::cache::Loaded>* out_loaded = nullptr,
                       bool yield_between_modules = false)
{
#ifndef __SWITCH2__
  fp16 = false;
#endif
  const lsfg::prepare::Options options{
      .precision = fp16 ? lsfg::shaders::Precision::low : lsfg::shaders::Precision::high,
      .graph = {.performance = performance, .lsfg4 = lsfg4},
  };

  u32 compiled = compiled_before;
  lsfg::prepare::Result result;
  const lsfg::ErrorCode prepared =
      lsfg::prepare::run(image, options, result, [&](const lsfg::prepare::ModuleReport& module) {
        DEBUG_LOG_FMT(VIDEO, "Frame generation: compiled {} ({} registers, {} bytes of scratch)",
                      module.name, module.registers, module.scratch_bytes);
        if (progress)
          progress(++compiled, total);
        if (yield_between_modules)
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
      });
  if (!lsfg::succeeded(prepared))
    return Describe(prepared);

  const std::string directory = GetCacheDirectory(performance, fp16, lsfg4);
  File::CreateFullPath(directory + DIR_SEP);
  if (const lsfg::ErrorCode written = lsfg::cache::write(directory, result.contents);
      !lsfg::succeeded(written))
  {
    return Describe(written);
  }

  auto read_back = std::make_shared<lsfg::cache::Loaded>();
  if (const lsfg::ErrorCode read = lsfg::cache::read(directory, *read_back);
      !lsfg::succeeded(read))
  {
    return Describe(read);
  }
  if (!lsfg::cache::same_modules(*read_back, result.contents))
    return "The shader cache did not read back the way it was written.";

  if (out_loaded)
    *out_loaded = std::move(read_back);
  return {};
}

bool TryLoadOrCompile(bool performance, bool fp16, bool lsfg4, std::vector<u8>& dll_bytes,
                      bool& dll_loaded, PreparedCacheEntry& out, std::string& out_error,
                      bool& out_cache_hit)
{
#ifndef __SWITCH2__
  fp16 = false;
#endif
  out_cache_hit = false;
  const auto expected_precision =
      fp16 ? lsfg::cache::Precision::low : lsfg::cache::Precision::high;
  const std::string directory = GetCacheDirectory(performance, fp16, lsfg4);
  auto loaded = std::make_shared<lsfg::cache::Loaded>();
  if (HasUsableManifest(directory, expected_precision) &&
      lsfg::succeeded(lsfg::cache::read(directory, *loaded)))
  {
    out.directory = directory;
    out.loaded = std::move(loaded);
    out.used_fp16 = fp16;
    out.used_lsfg4 = lsfg4;
    out.error.clear();
    out_cache_hit = true;
    return true;
  }

  if (!dll_loaded)
  {
    dll_bytes = ReadDll();
    dll_loaded = true;
  }
  if (dll_bytes.empty())
  {
    out_error = fmt::format("Lossless.dll could not be read from {}", GetDllPath());
    return false;
  }

  std::shared_ptr<lsfg::cache::Loaded> compiled;
  std::string error =
      PrepareSet(dll_bytes, performance, fp16, lsfg4, 0, 0, nullptr, &compiled, true);
  if (!error.empty())
  {
    out_error = std::move(error);
    return false;
  }

  out.directory = directory;
  out.loaded = std::move(compiled);
  out.used_fp16 = fp16;
  out.used_lsfg4 = lsfg4;
  out.error.clear();
  return true;
}

void ReapFinishedWorkerLocked()
{
  if (!s_prewarm.running.load(std::memory_order_acquire) ||
      !s_prewarm.done.load(std::memory_order_acquire))
  {
    return;
  }
  if (s_prewarm.worker.joinable())
    s_prewarm.worker.join();
  s_prewarm.running.store(false, std::memory_order_release);
  s_prewarm.done.store(false, std::memory_order_release);

  if (s_prewarm.cancel.load(std::memory_order_acquire))
    return;

  CacheSlot& slot = s_prewarm.slots[s_prewarm.active_slot];
  if (s_prewarm.pending_result_ok)
  {
    slot.ready = true;
    slot.failed = false;
    slot.entry = std::move(s_prewarm.pending_result);
  }
  else
  {
    slot.ready = false;
    slot.failed = true;
    slot.entry = std::move(s_prewarm.pending_result);
  }
}

void LaunchWorkerLocked(bool performance, bool request_fp16, bool request_lsfg4)
{
#ifndef __SWITCH2__
  request_fp16 = false;
#endif
  const u32 idx = SlotIndex(performance, request_fp16, request_lsfg4);
  s_prewarm.active_slot = idx;
  s_prewarm.active_performance = performance;
  s_prewarm.active_fp16 = request_fp16;
  s_prewarm.cancel.store(false, std::memory_order_release);
  s_prewarm.done.store(false, std::memory_order_release);
  s_prewarm.pending_result_ok = false;
  s_prewarm.pending_result = {};
  s_prewarm.running.store(true, std::memory_order_release);

  s_prewarm.worker = std::thread([performance, request_fp16, request_lsfg4]() {
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<u8> dll_bytes;
    bool dll_loaded = false;
    PreparedCacheEntry entry;
    std::string error;
    bool cache_hit = false;
    bool ok = false;
    const bool lsfg4 = request_lsfg4 && HasLsfg4(dll_bytes, dll_loaded);

#ifdef __SWITCH2__
    // (LSFG 4's shaders have one precision only)
    if (request_fp16 && !lsfg4 && !s_prewarm.cancel.load(std::memory_order_acquire))
    {
      std::string fp16_error;
      ok = TryLoadOrCompile(performance, true, false, dll_bytes, dll_loaded, entry, fp16_error,
                            cache_hit);
      if (!ok && !s_prewarm.cancel.load(std::memory_order_acquire))
      {
        WARN_LOG_FMT(VIDEO, "LSFG [DK3D]: FP16 shader preparation failed ({}); falling back to FP32",
                     fp16_error);
      }
    }
#endif
    if (!ok && !s_prewarm.cancel.load(std::memory_order_acquire))
    {
      ok = TryLoadOrCompile(performance, false, lsfg4, dll_bytes, dll_loaded, entry, error,
                            cache_hit);
      if (!ok)
        entry.error = std::move(error);
    }

    const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now() - t0)
                                .count();
    if (!s_prewarm.cancel.load(std::memory_order_acquire))
    {
      if (ok)
      {
        INFO_LOG_FMT(VIDEO, "LSFG [DK3D]: LSFG {} shaders ready in {} ({}, {}, cache {}, {} ms)",
                     entry.used_lsfg4 ? "4" : "3.1", entry.directory, performance ? "performance" : "quality",
                     entry.used_fp16 ? "fp16" : "fp32", cache_hit ? "HIT" : "MISS", elapsed_ms);
      }
      else
      {
        ERROR_LOG_FMT(VIDEO, "LSFG [DK3D]: shader preparation failed: {}", entry.error);
      }
    }

    {
      std::lock_guard lock{s_prewarm.mutex};
      s_prewarm.pending_result_ok = ok;
      s_prewarm.pending_result = std::move(entry);
      s_prewarm.done.store(true, std::memory_order_release);
    }
  });
}
}  // namespace

std::string GetDirectory()
{
  return File::GetUserPath(D_USER_IDX) + "lsfg" DIR_SEP;
}

std::string GetDllPath()
{
  return DolphinSwitch::FrameGeneration::GetDllPath();
}

std::string GetCacheDirectory(bool performance, bool fp16, bool lsfg4)
{
#ifdef __SWITCH2__
  // (uam2rt's Ampere code, apart from the Switch's: one SD card can serve both consoles)
  if (lsfg4)
    return GetDirectory() + "Cache-nx2" DIR_SEP "LSFG4";
  std::string dir = GetDirectory() +
                    (performance ? "Cache-nx2" DIR_SEP "Performance" : "Cache-nx2" DIR_SEP "Quality");
  if (fp16)
    dir += "-fp16";
  return dir;
#else
  (void)fp16;
  if (lsfg4)
    return GetDirectory() + "Cache" DIR_SEP "LSFG4";
  return GetDirectory() + (performance ? "Cache" DIR_SEP "Performance" : "Cache" DIR_SEP "Quality");
#endif
}

namespace
{
bool AreLsfg31ShadersPrepared()
{
  return HasUsableManifest(GetCacheDirectory(false, false), lsfg::cache::Precision::high) &&
         HasUsableManifest(GetCacheDirectory(true, false), lsfg::cache::Precision::high);
}
}  // namespace

ShaderStatus GetShaderStatus(bool request_lsfg4)
{
  std::vector<u8> dll_bytes;
  bool dll_loaded = false;
  if (request_lsfg4 && HasLsfg4(dll_bytes, dll_loaded) ?
          HasUsableManifest(GetCacheDirectory(false, false, true), lsfg::cache::Precision::high) :
          AreLsfg31ShadersPrepared())
  {
    return ShaderStatus::Prepared;
  }
  if (!File::Exists(GetDllPath()))
    return ShaderStatus::MissingDll;
  return ShaderStatus::NotPrepared;
}

std::string PrepareShaders(bool request_lsfg4, const PrepareProgress& progress)
{
  const std::vector<u8> image = ReadDll();
  if (image.empty())
    return fmt::format("Lossless.dll could not be read from {}", GetDllPath());

  if (request_lsfg4 && lsfg::shaders::has_lsfg4(image))
  {
    const u32 total = CountModules(image, false, true);
    const Common::HorizonClocks::ScopedCpuBoost boost;
    if (progress)
      progress(0, total);
    return PrepareSet(image, false, false, true, 0, total, progress);
  }

  const u32 quality_modules = CountModules(image, false, false);
  const u32 performance_modules = CountModules(image, true, false);
  if (quality_modules == 0 || performance_modules == 0)
    return Describe(lsfg::ErrorCode::shader_set_unknown);

  const Common::HorizonClocks::ScopedCpuBoost boost;

  const u32 total = quality_modules + performance_modules;
  if (progress)
    progress(0, total);

  if (std::string error = PrepareSet(image, false, false, false, 0, total, progress);
      !error.empty())
    return error;
  if (std::string error = PrepareSet(image, true, false, false, quality_modules, total, progress);
      !error.empty())
  {
    return error;
  }

  NOTICE_LOG_FMT(VIDEO, "Frame generation: prepared {} shaders from {}", total, GetDllPath());
  return {};
}

void StartPrewarm(bool performance, bool request_fp16, bool request_lsfg4)
{
  (void)PollPrepared(performance, request_fp16, request_lsfg4, nullptr);
}

PrewarmState PollPrepared(bool performance, bool request_fp16, bool request_lsfg4,
                          PreparedCacheEntry* out)
{
#ifndef __SWITCH2__
  request_fp16 = false;
#endif
  std::lock_guard lock{s_prewarm.mutex};
  ReapFinishedWorkerLocked();

  const u32 idx = SlotIndex(performance, request_fp16, request_lsfg4);
  const CacheSlot& slot = s_prewarm.slots[idx];
  if (slot.ready)
  {
    if (out)
      *out = slot.entry;
    return PrewarmState::Ready;
  }
  if (slot.failed)
  {
    if (out)
      *out = slot.entry;
    return PrewarmState::Failed;
  }

  if (s_prewarm.running.load(std::memory_order_acquire))
  {
    if (s_prewarm.active_slot != idx)
      s_prewarm.cancel.store(true, std::memory_order_release);
    return PrewarmState::Preparing;
  }

  LaunchWorkerLocked(performance, request_fp16, request_lsfg4);
  return PrewarmState::Preparing;
}

bool GetCachedPrepared(bool performance, bool request_fp16, bool request_lsfg4,
                       PreparedCacheEntry& out)
{
#ifndef __SWITCH2__
  request_fp16 = false;
#endif
  std::lock_guard lock{s_prewarm.mutex};
  ReapFinishedWorkerLocked();

  const CacheSlot& slot = s_prewarm.slots[SlotIndex(performance, request_fp16, request_lsfg4)];
  if (!slot.ready)
    return false;
  out = slot.entry;
  return true;
}

bool IsPrewarmInProgress()
{
  return s_prewarm.running.load(std::memory_order_acquire) &&
         !s_prewarm.done.load(std::memory_order_acquire);
}

void ShutdownPrewarm()
{
  std::thread worker;
  {
    std::lock_guard lock{s_prewarm.mutex};
    s_prewarm.cancel.store(true, std::memory_order_release);
    worker = std::move(s_prewarm.worker);
  }
  if (worker.joinable())
    worker.join();

  std::lock_guard lock{s_prewarm.mutex};
  s_prewarm.running.store(false, std::memory_order_release);
  s_prewarm.done.store(false, std::memory_order_release);
  s_prewarm.cancel.store(false, std::memory_order_release);
  s_prewarm.pending_result_ok = false;
  s_prewarm.pending_result = {};
  for (CacheSlot& slot : s_prewarm.slots)
    slot = {};
}
}  // namespace Deko3D::FrameGeneration
