// Copyright 2026 Dolphin Emulator Project
// Copyright 2026 PalindromicBreadLoaf (palindromicbreadloaf@tuta.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <memory>
#include <string>

#include "Common/CommonTypes.h"

namespace lsfg::cache
{
struct Loaded;
}

namespace Deko3D::FrameGeneration
{
enum class ShaderStatus
{
  MissingDll,
  NotPrepared,
  Prepared,
};

enum class PrewarmState
{
  Ready,
  Preparing,
  Failed,
};

struct PreparedCacheEntry
{
  std::string directory;
  std::shared_ptr<const lsfg::cache::Loaded> loaded;
  bool used_fp16 = false;
  std::string error;
};

std::string GetDirectory();
std::string GetDllPath();

std::string GetCacheDirectory(bool performance, bool fp16 = false);

ShaderStatus GetShaderStatus();

using PrepareProgress = std::function<void(u32 compiled, u32 total)>;

std::string PrepareShaders(const PrepareProgress& progress);

// 4-slot in-memory shader cache indexed by (performance ? 1 : 0) | (fp16 ? 2 : 0), backed by a
// non-blocking background worker so toggling LSFG in-game is instant without stalling rendering.
void StartPrewarm(bool performance, bool request_fp16);
PrewarmState PollPrepared(bool performance, bool request_fp16, PreparedCacheEntry* out = nullptr);
bool GetCachedPrepared(bool performance, bool request_fp16, PreparedCacheEntry& out);
bool IsPrewarmInProgress();
void ShutdownPrewarm();
}  // namespace Deko3D::FrameGeneration
