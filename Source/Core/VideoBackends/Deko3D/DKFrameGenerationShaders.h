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
  bool used_lsfg4 = false;
  std::string error;
};

std::string GetDirectory();
std::string GetDllPath();

std::string GetCacheDirectory(bool performance, bool fp16 = false, bool lsfg4 = false);

// LSFG 4 needs the Lossless.dll of Lossless Scaling 3.3 or later. With an older one, asking for it
// gives LSFG 3.1.
ShaderStatus GetShaderStatus(bool request_lsfg4);

using PrepareProgress = std::function<void(u32 compiled, u32 total)>;

std::string PrepareShaders(bool request_lsfg4, const PrepareProgress& progress);

// In-memory shader cache indexed by (performance ? 1 : 0) | (fp16 ? 2 : 0) | (lsfg4 ? 4 : 0), backed
// by a non-blocking background worker so toggling LSFG in-game is instant without stalling rendering.
void StartPrewarm(bool performance, bool request_fp16, bool request_lsfg4);
PrewarmState PollPrepared(bool performance, bool request_fp16, bool request_lsfg4,
                          PreparedCacheEntry* out = nullptr);
bool GetCachedPrepared(bool performance, bool request_fp16, bool request_lsfg4,
                       PreparedCacheEntry& out);
bool IsPrewarmInProgress();
void ShutdownPrewarm();
}  // namespace Deko3D::FrameGeneration
