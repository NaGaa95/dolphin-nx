// Copyright 2011 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

// File description
// -------------
// Purpose of this file: Collect boot settings for Core::Init()

// Call sequence: This file has one of the first function called when a game is booted,
// the boot sequence in the code is:

// DolphinWX:    FrameTools.cpp         StartGame
// Core          BootManager.cpp        BootCore
//               Core.cpp               Init                     Thread creation
//                                      EmuThread                Calls CBoot::BootUp
//               Boot.cpp               CBoot::BootUp()
//                                      CBoot::EmulatedBS2_Wii() / GC() or Load_BS2()

#include "Core/BootManager.h"

#include <cstdlib>

#include <fmt/format.h>

#include "Common/CommonTypes.h"
#include "Common/Config/Config.h"
#include "Common/FileUtil.h"

#include "Core/AchievementManager.h"
#include "Core/Boot/Boot.h"
#include "Core/Config/GraphicsSettings.h"
#include "Core/Config/MainSettings.h"
#include "Core/ConfigLoaders/BaseConfigLoader.h"
#include "Core/ConfigLoaders/NetPlayConfigLoader.h"
#include "Core/ConfigManager.h"
#include "Core/Core.h"
#include "Core/HW/EXI/EXI.h"
#include "Core/HW/SI/SI.h"
#include "Core/HW/SI/SI_Device.h"
#include "Core/HW/Sram.h"
#include "Core/Movie.h"
#include "Core/NetPlayProto.h"
#include "Core/System.h"
#include "Core/WiiRoot.h"

#include "DiscIO/Enums.h"

namespace BootManager
{
// Boot the ISO or file
bool BootCore(Core::System& system, std::unique_ptr<BootParameters> boot,
              const WindowSystemInfo& wsi, ConfigReadyCallback config_ready_callback)
{
  if (!boot)
    return false;

  SConfig& StartUp = SConfig::GetInstance();

  if (!StartUp.SetPathsAndGameMetadata(system, *boot))
    return false;

  if (config_ready_callback && !config_ready_callback())
  {
    // A frontend may reject the launch after reading the game's configuration (an unsafe save
    // location): its layers must not leak into the next launch.
    Config::ClearCurrentRunLayer();
    Config::RemoveLayer(Config::LayerType::Movie);
    Config::RemoveLayer(Config::LayerType::Netplay);
    Config::RemoveLayer(Config::LayerType::GlobalGame);
    Config::RemoveLayer(Config::LayerType::LocalGame);
    StartUp.ResetRunningGameMetadata();
    return false;
  }

#ifdef __SWITCH__
  // Chosen once the game's layers are in, before Core::Init makes Mesa's context, so per-game
  // choices apply; Main.cpp restores the launcher's nvc0 defaults afterwards.
  const std::string graphics_backend = Config::Get(Config::MAIN_GFX_BACKEND);
  const bool use_opengl = graphics_backend == "OGL";
  const bool use_zink = use_opengl && Config::Get(Config::GFX_SWITCH_USE_ZINK);
  setenv("MESA_SWITCH_GL_DRIVER", use_zink ? "zink" : "nvc0", 1);
  const bool use_glthread = use_opengl && Config::Get(Config::GFX_SWITCH_GLTHREAD);
  setenv("MESA_SWITCH_GLTHREAD", use_glthread ? "1" : "0", 1);

  // Unset VBI skip means Auto: on for GameCube titles.
  const Config::Location& vi_skip = Config::GFX_HACK_VI_SKIP.GetLocation();
  if (!system.IsWii() && Config::GetActiveLayerForConfig(vi_skip) == Config::LayerType::Base &&
      !Config::GetLayer(Config::LayerType::Base)->Exists(vi_skip))
  {
    Config::SetCurrent(Config::GFX_HACK_VI_SKIP, true);
  }

#endif

  // Movie settings
  auto& movie = system.GetMovie();
  if (movie.IsPlayingInput() && movie.IsConfigSaved())
  {
    for (ExpansionInterface::Slot slot : ExpansionInterface::MEMCARD_SLOTS)
    {
      if (movie.IsUsingMemcard(slot) && movie.IsStartingFromClearSave() && !system.IsWii())
      {
        const auto raw_path =
            File::GetUserPath(D_GCUSER_IDX) +
            fmt::format("Movie{}.raw", slot == ExpansionInterface::Slot::A ? 'A' : 'B');
        if (File::Exists(raw_path))
          File::Delete(raw_path);

        const auto movie_path = File::GetUserPath(D_GCUSER_IDX) + "Movie";
        if (File::Exists(movie_path))
          File::DeleteDirRecursively(movie_path);
      }
    }
  }

  if (NetPlay::IsNetPlayRunning())
  {
    const NetPlay::NetSettings* netplay_settings = boot->boot_session_data.GetNetplaySettings();
    if (!netplay_settings)
      return false;

    Config::AddLayer(ConfigLoaders::GenerateNetPlayConfigLoader(*netplay_settings));
    StartUp.bCopyWiiSaveNetplay = netplay_settings->savedata_load;
  }

  // Override out-of-region languages/countries to prevent games from crashing or behaving oddly
  if (!Config::Get(Config::MAIN_OVERRIDE_REGION_SETTINGS))
  {
    Config::SetCurrent(
        Config::MAIN_GC_LANGUAGE,
        DiscIO::ToGameCubeLanguage(StartUp.GetLanguageAdjustedForRegion(false, StartUp.m_region)));

    if (system.IsWii())
    {
      const u32 wii_language =
          static_cast<u32>(StartUp.GetLanguageAdjustedForRegion(true, StartUp.m_region));
      if (wii_language != Config::Get(Config::SYSCONF_LANGUAGE))
        Config::SetCurrent(Config::SYSCONF_LANGUAGE, wii_language);

      const u8 country_code = static_cast<u8>(Config::Get(Config::SYSCONF_COUNTRY));
      if (StartUp.m_region != DiscIO::SysConfCountryToRegion(country_code))
      {
        switch (StartUp.m_region)
        {
        case DiscIO::Region::NTSC_J:
          Config::SetCurrent(Config::SYSCONF_COUNTRY, 0x01);  // Japan
          break;
        case DiscIO::Region::NTSC_U:
          Config::SetCurrent(Config::SYSCONF_COUNTRY, 0x31);  // United States
          break;
        case DiscIO::Region::PAL:
          Config::SetCurrent(Config::SYSCONF_COUNTRY, 0x6c);  // Switzerland
          break;
        case DiscIO::Region::NTSC_K:
          Config::SetCurrent(Config::SYSCONF_COUNTRY, 0x88);  // South Korea
          break;
        default:
          break;
        }
      }
    }
  }

  // Some NTSC Wii games such as Doc Louis's Punch-Out!! and
  // 1942 (Virtual Console) crash if the PAL60 option is enabled
  if (system.IsWii() && DiscIO::IsNTSC(StartUp.m_region) && Config::Get(Config::SYSCONF_PAL60))
    Config::SetCurrent(Config::SYSCONF_PAL60, false);

  // 50Hz progressive scan is not a valid setting on real consoles.
  // It causes the "Visual Controller Test" homebrew to just show a black screen.
  if (system.IsWii() && StartUp.m_region == DiscIO::Region::PAL &&
      !Config::Get(Config::SYSCONF_PAL60) && Config::Get(Config::SYSCONF_PROGRESSIVE_SCAN))
  {
    Config::SetCurrent(Config::SYSCONF_PROGRESSIVE_SCAN, false);
  }

  // Disable loading time emulation for Riivolution-patched games until we have proper emulation.
  if (!boot->riivolution_patches.empty())
    Config::SetCurrent(Config::MAIN_FAST_DISC_SPEED, true);

  if (system.IsTriforce())
  {
    // Attach Triforce Baseboard hardware if not overridden in any layer.
    // Users may set these in their GameConfig if they want them not automatically attached.
    if (GetActiveLayerForConfig(Config::MAIN_SERIAL_PORT_1) == Config::LayerType::Base)
    {
      Config::SetCurrent(Config::MAIN_SERIAL_PORT_1, ExpansionInterface::EXIDeviceType::Baseboard);
    }
    if (GetActiveLayerForConfig(Config::GetInfoForSIDevice(0)) == Config::LayerType::Base)
    {
      Config::SetCurrent(Config::GetInfoForSIDevice(0),
                         SerialInterface::SIDevices::SIDEVICE_AM_BASEBOARD);
    }

    // Mario Kart Arcade GP has widescreen heuristic issues.
    // All Triforce games are 4:3 so we'll just disable the heuristic for now.
    if (GetActiveLayerForConfig(Config::GFX_SUGGESTED_ASPECT_RATIO) == Config::LayerType::Base)
    {
      Config::SetCurrent(Config::GFX_SUGGESTED_ASPECT_RATIO, AspectMode::ForceStandard);
    }
  }

  system.Initialize();

  Core::UpdateWantDeterminism(system, /*initial*/ true);

  ConfigLoaders::TransferSYSCONFControlToGuest();

  if (system.IsWii())
  {
    Core::InitializeWiiRoot(Core::WantsDeterminism());

    // Ensure any new settings are written to the SYSCONF
    if (!Core::WantsDeterminism())
    {
      Core::BackupWiiSettings();
      ConfigLoaders::SaveToSYSCONF(Config::LayerType::Meta,
                                   ConfigLoaders::SkipIfControlledByGuest::No);
    }
    else
    {
      ConfigLoaders::SaveToSYSCONF(
          Config::LayerType::Meta, ConfigLoaders::SkipIfControlledByGuest::No,
          [](const Config::Location& location) {
            return Config::GetActiveLayerForConfig(location) >= Config::LayerType::Movie;
          });
    }
  }

  AchievementManager::GetInstance().CloseGame();

#ifdef __SWITCH__
  if (!system.IsWii() && !Config::Get(Config::MAIN_SKIP_IPL) &&
      std::holds_alternative<BootParameters::Disc>(boot->parameters))
  {
    std::string ipl_path;
    switch (StartUp.m_region)
    {
    case DiscIO::Region::NTSC_J:
    case DiscIO::Region::NTSC_U:
    case DiscIO::Region::PAL:
    case DiscIO::Region::DEV:
      ipl_path = Config::GetBootROMPath(Config::GetDirectoryForRegion(StartUp.m_region));
      break;
    default:
      break;
    }
    if (ipl_path.empty() || !File::Exists(ipl_path))
      Config::SetCurrent(Config::MAIN_SKIP_IPL, true);
  }
#endif

  const bool load_ipl = !system.IsWii() && !Config::Get(Config::MAIN_SKIP_IPL) &&
                        std::holds_alternative<BootParameters::Disc>(boot->parameters);
  if (load_ipl)
  {
    return Core::Init(
        system,
        std::make_unique<BootParameters>(
            BootParameters::IPL{StartUp.m_region,
                                std::move(std::get<BootParameters::Disc>(boot->parameters))},
            std::move(boot->boot_session_data)),
        wsi);
  }
  return Core::Init(system, std::move(boot), wsi);
}

void RestoreConfig()
{
  Core::ShutdownWiiRoot();

  if (Core::WiiRootIsTemporary())
  {
    ConfigLoaders::TransferSYSCONFControlFromGuest(ConfigLoaders::WriteBackChangedValues::No);
  }
  else
  {
    Core::RestoreWiiSettings(Core::RestoreReason::EmulationEnd);
    ConfigLoaders::TransferSYSCONFControlFromGuest(ConfigLoaders::WriteBackChangedValues::Yes);
  }

  Config::ClearCurrentRunLayer();
  Config::RemoveLayer(Config::LayerType::Movie);
  Config::RemoveLayer(Config::LayerType::Netplay);
  Config::RemoveLayer(Config::LayerType::GlobalGame);
  Config::RemoveLayer(Config::LayerType::LocalGame);
  SConfig::GetInstance().ResetRunningGameMetadata();
}

}  // namespace BootManager
