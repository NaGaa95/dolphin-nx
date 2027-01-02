// Copyright 2026 Dolphin Emulator Project
// Copyright 2026 PalindromicBreadLoaf (palindromicbreadloaf@tuta.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <memory>

#include "Common/CommonTypes.h"

class AbstractTexture;
class GBAHostInterface;

namespace HW::GBA
{
class Core;
}

namespace DolphinSwitch::GBAOverlay
{
std::unique_ptr<GBAHostInterface> CreateHost(std::weak_ptr<HW::GBA::Core> core);

void Draw();

void ReleaseTextures();

// GameShare: the GBAs on these ports (one bit per port) are on the guests' own screens, not drawn
// over this console's picture
void SetGuestPorts(u32 ports);
u32 GetGuestPorts();
// The port's GBA screen as Draw last uploaded it (null while that GBA has shown nothing)
const AbstractTexture* GetTexture(int port);
}
