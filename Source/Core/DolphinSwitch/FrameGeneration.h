// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

namespace DolphinSwitch::FrameGeneration
{
// Lossless.dll in the folder homebrew share, looked for before Dolphin's own.
constexpr const char* SHARED_DLL_PATH = "sdmc:/config/lsfg/Lossless.dll";
constexpr const char* DLL_PATH = "sdmc:/switch/dolphin/lsfg/Lossless.dll";

// The Lossless.dll in use: the shared one when it is there, else Dolphin's own.
const char* GetDllPath();
bool IsDllInstalled();
// Moves Dolphin's own Lossless.dll to the shared folder, unless that has one already.
void ShareDll();
bool AreDekoShadersPrepared();
bool IsAvailable();
bool IsEnabled();
bool IsHighFPSPassthrough();
// Switch 2: whether to ask for the docked 120 Hz output (nx2DisplaySetFrameGeneration), for the main loop.
bool WantsHighRefresh();
bool RequestEnabled(bool enabled);
std::string GetStatus();

void BeginDekoSession();
void EndDekoSession();
void SetDekoHighFPSPassthrough(bool passthrough);
void DisableDekoSession(const std::string& reason);
}
