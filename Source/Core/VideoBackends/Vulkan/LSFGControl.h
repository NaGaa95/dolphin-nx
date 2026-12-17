// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

namespace Vulkan::LSFG
{
// Lossless Scaling ships the shaders separately. Dolphin never bundles the proprietary DLL.
bool IsDllInstalled();
bool IsPrepared();
bool IsAvailable();
bool IsEnabled();
bool IsHighFPSPassthrough();
bool IsDeviceFp16Enabled();
bool RequestEnabled(bool enabled);
std::string GetStatus();
}  // namespace Vulkan::LSFG
