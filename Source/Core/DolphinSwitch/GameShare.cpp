// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DolphinSwitch/GameShare.h"

#if defined(__SWITCH2__)

#include <algorithm>
#include <array>
#include <atomic>
#include <string>
#include <vector>

#include "AudioCommon/Mixer.h"
#include "Common/Config/Config.h"
#include "Common/nx2_gameshare.h"
#include "Core/Config/MainSettings.h"
#include "Core/Config/WiimoteSettings.h"
#include "Core/Core.h"
#include "Core/HW/GBAPad.h"
#include "Core/HW/GCPad.h"
#include "Core/HW/SI/SI_Device.h"
#include "Core/HW/Wiimote.h"
#include "DolphinSwitch/GBAOverlay.h"
#include "InputCommon/ControllerEmu/ControllerEmu.h"
#include "InputCommon/ControllerInterface/ControllerInterface.h"
#include "InputCommon/InputConfig.h"
#include "VideoCommon/AbstractGfx.h"

namespace DolphinSwitch::GameShare
{
namespace
{
constexpr int PORT_COUNT = 4;
constexpr int MAX_GUESTS = NX2_GAMESHARE_MAX_GUESTS;
static_assert(MAX_GUESTS == AbstractGfx::MAX_GUEST_SCREENS);
// The first guest's GBA (GameCube port 2), and then the next guests'
constexpr int GBA_PORT = 1;

bool s_requested = false;
bool s_is_wii = false;
std::atomic<Role> s_role{Role::Player2};
// The guests that have a player: a guest keeps it when it leaves
std::atomic<int> s_guests{1};
// Each GBA is heard by its player only
std::atomic<bool> s_split_gbas{false};
bool s_devices_saved = false;
std::array<std::string, PORT_COUNT> s_gc_devices;
std::array<std::string, PORT_COUNT> s_wii_devices;
std::array<std::string, PORT_COUNT> s_gba_devices;
std::array<SerialInterface::SIDevices, PORT_COUNT> s_si_devices{};
std::array<WiimoteSource, PORT_COUNT> s_wiimote_sources{};

// The backend's screens on the guests' windows, made before matchmaking with the emulation paused
bool OpenScreen(int guest, void* window, int, int, void*)
{
  return g_gfx && g_gfx->OpenGuestScreen(guest, window);
}

void CloseScreens(void*)
{
  // (a backend that already shut down closed its screens there)
  if (g_gfx)
    g_gfx->CloseGuestScreens();
}

std::string DeviceOf(InputConfig* config, int port)
{
  const auto* controller = config->GetController(port);
  return controller ? controller->GetDefaultDevice().ToString() : std::string{};
}

void SetDevice(InputConfig* config, int port, const std::string& device)
{
  auto* const controller = config->GetController(port);
  if (!controller || controller->GetDefaultDevice().ToString() == device)
    return;
  controller->SetDefaultDevice(device);
  controller->UpdateReferences(g_controller_interface);
}

void SaveDevices()
{
  if (s_devices_saved)
    return;
  for (int port = 0; port < PORT_COUNT; ++port)
  {
    s_gc_devices[port] = DeviceOf(Pad::GetConfig(), port);
    s_wii_devices[port] = DeviceOf(Wiimote::GetConfig(), port);
    s_gba_devices[port] = DeviceOf(Pad::GetGBAConfig(), port);
    s_si_devices[port] = Config::Get(Config::GetInfoForSIDevice(port));
    s_wiimote_sources[port] = Config::Get(Config::GetInfoForWiimoteSource(port));
  }
  s_devices_saved = true;
}

bool GuestGBAs()
{
  const Role role = s_role.load();
  return !s_is_wii && (role == Role::GBA || role == Role::EveryoneGBA);
}

// The guests up to the last one that has joined
int CountGuests()
{
  int guests = s_guests.load();
  for (int guest = guests; guest < MAX_GUESTS; ++guest)
  {
    if (nx2GameShareGuestConnected(guest))
      guests = guest + 1;
  }
  return guests;
}

// What a guest's GameCube port holds, and what one of this console's does
SerialInterface::SIDevices GetGuestSIDevice(int port)
{
  if (GuestGBAs())
    return SerialInterface::SIDEVICE_GC_GBA_EMULATED;
  const SerialInterface::SIDevices device = s_si_devices[port];
  return device == SerialInterface::SIDEVICE_NONE ||
                 device == SerialInterface::SIDEVICE_GC_GBA_EMULATED ?
             SerialInterface::SIDEVICE_GC_CONTROLLER :
             device;
}

SerialInterface::SIDevices GetOwnSIDevice(int port)
{
  const SerialInterface::SIDevices device = s_si_devices[port];
  const bool player = port == 0 || device != SerialInterface::SIDEVICE_NONE;
  return s_role.load() == Role::EveryoneGBA && player ? SerialInterface::SIDEVICE_GC_GBA_EMULATED :
                                                        device;
}

// The guests take the controllers of their players and the console's controllers move up behind
// them, in order. In the GBA roles, the guests' GameCube ports hold GBAs that they play.
void ApplyRoles()
{
  const int guests = s_guests.load();
  const int first = s_role.load() == Role::Player1 ? 0 : 1;
  const auto is_guest = [=](int port) { return port >= first && port < first + guests; };
  const auto original = [=](int port) { return port < first ? port : port - guests; };
  const auto source = [&](const std::array<std::string, PORT_COUNT>& devices, int port) {
    return is_guest(port) ? "GameShare/" + std::to_string(port - first) + "/Joypad" :
                            devices[original(port)];
  };
  {
    const auto lock = ControllerEmu::EmulatedController::GetStateLock();
    for (int port = 0; port < PORT_COUNT; ++port)
    {
      SetDevice(Pad::GetConfig(), port, source(s_gc_devices, port));
      SetDevice(Wiimote::GetConfig(), port, source(s_wii_devices, port));
      SetDevice(Pad::GetGBAConfig(), port, source(s_gba_devices, port));
    }
  }

  // The guests' GBAs are on their own screens, not over this console's picture
  const bool split = GuestGBAs() && nx2GameShareSeparateActive();
  GBAOverlay::SetGuestPorts(split ? ((1u << guests) - 1) << GBA_PORT : 0);
  s_split_gbas.store(split);

  // The guests' ports are plugged in, and the ports behind them follow their controllers. Never
  // under the state lock: a Wii Remote source change refreshes the devices and takes the device
  // mutex.
  Config::ConfigChangeCallbackGuard config_guard;
  for (int port = 0; port < PORT_COUNT; ++port)
  {
    const bool guest = is_guest(port);
    if (s_is_wii)
    {
      Config::SetCurrent(Config::GetInfoForWiimoteSource(port),
                         guest ? WiimoteSource::Emulated : s_wiimote_sources[original(port)]);
    }
    else
    {
      Config::SetCurrent(Config::GetInfoForSIDevice(port),
                         guest ? GetGuestSIDevice(port) : GetOwnSIDevice(original(port)));
    }
    // (MixAudio takes the GBAs' sound from the mixer)
    Config::SetCurrent(Config::MAIN_GBA_AUDIO_OUTPUT_ENABLED[port], split);
  }
  Config::SetCurrent(Config::MAIN_GBA_AUDIO_ROUTING_ENABLED, split);
}

void RestoreDevices()
{
  if (!s_devices_saved)
    return;
  {
    const auto lock = ControllerEmu::EmulatedController::GetStateLock();
    for (int port = 0; port < PORT_COUNT; ++port)
    {
      SetDevice(Pad::GetConfig(), port, s_gc_devices[port]);
      SetDevice(Wiimote::GetConfig(), port, s_wii_devices[port]);
      SetDevice(Pad::GetGBAConfig(), port, s_gba_devices[port]);
    }
  }
  s_devices_saved = false;
}
}  // namespace

void Configure(bool requested)
{
  s_requested = requested;
  nx2GameShareConfigure(requested, false);
}

bool Requested()
{
  return s_requested;
}

bool Active()
{
  return nx2GameShareActive();
}

BeginResult Begin(Core::System& system, bool is_wii, std::string* error)
{
  if (!s_requested || nx2GameShareActive())
    return BeginResult::Started;
  s_is_wii = is_wii;
  Role role = static_cast<Role>(
      std::clamp(Config::Get(Config::MAIN_SWITCH_GAMESHARE_PLAYER), 0, ROLE_COUNT - 1));
  if (!RoleAvailable(role))
    role = Role::Player2;
  s_role.store(role);
  s_guests.store(1);
  nx2GameShareSetSwapRoles(role == Role::Player1);
  SaveDevices();

  // (the game waits, and nothing presents, while the matchmaking applet runs)
  Core::CPUThreadGuard guard(system);
  static const Nx2GameShareScreen screen = {OpenScreen, CloseScreens, nullptr};
  const bool separate = g_gfx && g_gfx->SupportsGuestScreens();
  const int max_guests = role == Role::EveryoneGBA ? MAX_GUESTS : 1;
  char text[256] = {};
  switch (nx2GameShareBegin(max_guests, separate ? &screen : nullptr, text, sizeof(text)))
  {
  case Nx2GameShare_Started:
    s_guests.store(CountGuests());
    ApplyRoles();
    return BeginResult::Started;
  case Nx2GameShare_Cancelled:
    return BeginResult::Cancelled;
  default:
    if (error)
      *error = std::string("GameShare could not start:\n") + text;
    return BeginResult::Failed;
  }
}

bool Update(Core::System& system)
{
  nx2GameShareUpdate();
  const int guests = CountGuests();
  if (guests == s_guests.load())
    return false;
  s_guests.store(guests);
  Core::CPUThreadGuard guard(system);
  ApplyRoles();
  return true;
}

Role GetRole()
{
  return s_role.load();
}

bool RoleAvailable(Role role)
{
  return !s_is_wii || (role != Role::GBA && role != Role::EveryoneGBA);
}

void SetRole(Core::System& system, Role role)
{
  if (!nx2GameShareActive() || !RoleAvailable(role))
    return;
  s_role.store(role);
  nx2GameShareSetSwapRoles(role == Role::Player1);
  Core::CPUThreadGuard guard(system);
  ApplyRoles();
}

bool GuestsUseMenu()
{
  return s_role.load() != Role::EveryoneGBA;
}

u64 GetMenuButtons()
{
  u64 buttons = 0;
  if (GuestsUseMenu())
  {
    for (int guest = 0; guest < MAX_GUESTS; ++guest)
      buttons |= nx2GameShareGetGuestButtons(guest);
  }
  return buttons;
}

void End()
{
  GBAOverlay::SetGuestPorts(0);
  s_split_gbas.store(false);
  RestoreDevices();
  nx2GameShareEnd();
  s_requested = false;
}

void CopyFrameToGuests()
{
  if (!g_gfx || !nx2GameShareSeparateActive())
    return;
  for (int guest = 0; guest < MAX_GUESTS; ++guest)
  {
    if (!nx2GameShareGuestConnected(guest))
      continue;
    // The guest's GBA, once it shows something; else this console's picture
    g_gfx->CopyToGuestScreen(guest,
                             GuestGBAs() ? GBAOverlay::GetTexture(GBA_PORT + guest) : nullptr);
  }
}

void MixAudio(Mixer& mixer, s16* samples, u32 frames, int volume)
{
  if (!nx2GameShareSeparateActive())
    return;
  if (!s_split_gbas.load())
  {
    for (int guest = 0; guest < MAX_GUESTS; ++guest)
      nx2GameShareWriteGuestAudio(guest, samples, frames);
    return;
  }

  const std::size_t count = std::size_t{frames} * 2;
  const auto mix = [count](s16* target, const std::vector<s16>& sound) {
    for (std::size_t i = 0; i < count; ++i)
      target[i] = static_cast<s16>(std::clamp(target[i] + sound[i], -32768, 32767));
  };
  // (the audio thread's)
  static std::array<std::vector<s16>, PORT_COUNT> gbas;
  static std::vector<s16> guest_samples;
  const int guests = s_guests.load();
  for (int port = 0; port < PORT_COUNT; ++port)
  {
    std::vector<s16>& gba = gbas[port];
    gba.resize(count);
    mixer.MixGBA(port, gba.data(), frames);
    if (volume != 100)
    {
      for (s16& sample : gba)
        sample = static_cast<s16>(sample * volume / 100);
    }
  }
  for (int guest = 0; guest < guests; ++guest)
  {
    guest_samples.assign(samples, samples + count);
    mix(guest_samples.data(), gbas[GBA_PORT + guest]);
    nx2GameShareWriteGuestAudio(guest, guest_samples.data(), frames);
  }
  for (int port = 0; port < PORT_COUNT; ++port)
  {
    if (port < GBA_PORT || port >= GBA_PORT + guests)
      mix(samples, gbas[port]);
  }
}
}  // namespace DolphinSwitch::GameShare

#else

namespace DolphinSwitch::GameShare
{
void Configure(bool)
{
}
bool Requested()
{
  return false;
}
bool Active()
{
  return false;
}
BeginResult Begin(Core::System&, bool, std::string* error)
{
  if (error)
    *error = "GameShare needs a Nintendo Switch 2";
  return BeginResult::Failed;
}
bool Update(Core::System&)
{
  return false;
}
Role GetRole()
{
  return Role::Player2;
}
bool RoleAvailable(Role)
{
  return false;
}
void SetRole(Core::System&, Role)
{
}
bool GuestsUseMenu()
{
  return false;
}
u64 GetMenuButtons()
{
  return 0;
}
void End()
{
}
void CopyFrameToGuests()
{
}
void MixAudio(Mixer&, s16*, u32, int)
{
}
}  // namespace DolphinSwitch::GameShare

#endif
