// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// GameShare (Switch 2): another Nintendo Switch or Switch 2 console joins a local GameShare session
// (Common/nx2_gameshare) and plays the game with this console; up to three when everyone plays a
// GBA. Each gets a screen of its own on the Vulkan and Deko3D backends (a copy of this console's
// picture, or the screen of the GBA it plays), or mirrors this console's screen on OpenGL, and its
// controller drives one player ("GameShare/0/Joypad" to "GameShare/2/Joypad"). On the Switch these
// do nothing.

#include <string>

#include "Common/CommonTypes.h"

class Mixer;

namespace Core
{
class System;
}

namespace DolphinSwitch::GameShare
{
// What the guest consoles play (Switch/GameSharePlayer); a second and third guest take the players
// after the first one's
enum class Role
{
  Player2,      // GameCube port 2 or Wii Remote 2
  Player1,      // port 1 or Wii Remote 1; this console's controllers move to the next players
  GBA,          // a Game Boy Advance on GameCube port 2, its screen on the guest's (GameCube games)
  EveryoneGBA,  // the same, and this console plays one on port 1
};
constexpr int ROLE_COUNT = 4;

enum class BeginResult
{
  Started,
  Cancelled,
  Failed,
};

// The launcher asked for this game to run with GameShare
void Configure(bool requested);
bool Requested();
bool Active();
// Once the game runs: the emulation pauses, the backend opens the guests' screens, the system's
// matchmaking applet runs and the guests take their players
BeginResult Begin(Core::System& system, bool is_wii, std::string* error);
// Every host loop iteration. Returns whether the players changed.
bool Update(Core::System& system);
Role GetRole();
bool RoleAvailable(Role role);
// The quick menu's GameShare player
void SetRole(Core::System& system, Role role);
// The guests open and use the quick menu too, unless everyone plays a GBA: they can't see it then
bool GuestsUseMenu();
// The guests' buttons for it
u64 GetMenuButtons();
// Once the core has shut down
void End();
// The presenter, after the frame's drawing (quick menu included) and before its present
void CopyFrameToGuests();
// The audio thread: what this console plays goes to the guests too. A GBA is heard by its player
// only.
void MixAudio(Mixer& mixer, s16* samples, u32 frames, int volume);
}  // namespace DolphinSwitch::GameShare
