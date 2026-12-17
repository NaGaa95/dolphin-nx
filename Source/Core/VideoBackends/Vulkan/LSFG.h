// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <span>

#include "VideoBackends/Vulkan/Constants.h"
#include "VideoBackends/Vulkan/LSFGControl.h"

namespace Vulkan::LSFG
{
void BeginSession();
void EndSession();

bool IsSessionPrepared();
void DisableSession(const char* reason);
void SetDeviceFp16Enabled(bool enabled);

// Swapchain handles remain owned by Dolphin.
bool RegisterSwapChain(VkSwapchainKHR swapchain, VkExtent2D extent,
                       std::span<const VkImage> images);
void UnregisterSwapChain();

VkResult Present(VkQueue queue, const VkPresentInfoKHR& present_info);

}  // namespace Vulkan::LSFG
