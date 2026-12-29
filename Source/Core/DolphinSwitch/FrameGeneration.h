// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <string>

#include "Common/SwitchLSFGScheduler.h"

namespace DolphinSwitch::FrameGeneration
{
// Lossless.dll in the folder homebrew share, looked for before Dolphin's own.
constexpr const char* SHARED_DLL_PATH = "sdmc:/config/lsfg/Lossless.dll";
constexpr const char* DLL_PATH = "sdmc:/switch/dolphin/lsfg/Lossless.dll";

struct RuntimeSettings
{
  SwitchLSFGMode mode = SwitchLSFGMode::Adaptive;
  std::uint32_t multiplier = 2;  // 2..4
  std::uint32_t target_fps = 0;  // 0 = auto display refresh, or 50/60/90/120
#ifdef __SWITCH2__
  float flow_scale = 0.5f;
#else
  float flow_scale = 0.25f;
#endif
  bool performance = true;
  bool lsfg4 = false;         // LSFG 4 if Lossless.dll has it, else LSFG 3.1
  bool high_refresh = false;  // Switch 2 docked 120 Hz option
  bool fp16 = false;          // Switch 2 only (forced false on Switch 1)
};

// Open MAKO post-processing settings (completely independent of LSFG / Lossless.dll).
struct MakoPostConfig
{
  bool scaler_enabled = false;
  std::uint32_t scaler_sharpness = 50;  // 0..100
  bool smaa_enabled = false;
};

// The Lossless.dll in use: the shared one when it is there, else Dolphin's own.
const char* GetDllPath();
bool IsDllInstalled();
// Whether it has shaders in half precision: Lossless Scaling 3.3 and later do not. Reads the file.
bool DllHasFp16();
// Moves Dolphin's own Lossless.dll to the shared folder, unless that has one already.
void ShareDll();
bool AreDekoShadersPrepared();
bool IsPrepared();
bool IsAvailable();
bool IsPreparing();
bool IsEnabled();
bool IsHighFPSPassthrough();
// Switch 2: whether to ask for the docked 120 Hz output (nx2DisplaySetFrameGeneration), for the
// main loop.
bool WantsHighRefresh();
bool WantsFp16();
bool RequestEnabled(bool enabled);
std::string GetStatus();

void ReloadRuntimeSettings();
RuntimeSettings GetRuntimeSettings();
MakoPostConfig GetMakoPostConfig();
SwitchLSFGMode GetMode();
std::uint32_t GetMultiplier();
std::uint32_t GetTargetFps();

// Monotonic session-reset flag set whenever LSFG is toggled on/off.
bool ConsumeSessionReset();

// Fast-forward / emulation speed tracking for SwitchLSFGScheduler.
std::uint32_t GetSpeedControlState();

// Per-present metadata shared with Vulkan LSFG (on its submit thread) and SaltyNX FPS reporting.
void SetNextPresentIsUnique(bool is_unique);
bool ConsumeNextPresentIsUnique();
void AddGeneratedCount(std::uint32_t count);
std::uint32_t TakeGeneratedCount();

// Feeds smoothed source FPS from either backend so Switch 2 docked 120 Hz latches cleanly on
// 50/60 FPS games.
void ReportSmoothedSourceFps(float fps);

void BeginDekoSession();
void EndDekoSession();
void SetDekoHighFPSPassthrough(bool passthrough);
void SetDekoPreparing(bool preparing);
void SetDekoFifoPacingActive(bool active);
bool IsDekoFifoPacingActive();
void DisableDekoSession(const std::string& reason);
}  // namespace DolphinSwitch::FrameGeneration
