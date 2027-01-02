// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Common/CommonTypes.h"
#include "DiscIO/Enums.h"

namespace DiscIO::Riivolution
{
struct Disc;
}

namespace DolphinSwitch::Tools
{
enum class Result
{
  Success,
  Cancelled,
  NotFound,
  InvalidData,
  Duplicate,
  NoSpace,
  Unsupported,
  IoError,
};

const char* ResultMessage(Result result);

Result ClearGameSettings(const std::string& game_id, u16 revision,
                         std::span<const std::string_view> entry_keys, std::size_t* removed,
                         std::string* error = nullptr);

enum class ModType
{
  Patch,
  ActionReplay,
  Gecko,
};

struct ModEntry
{
  ModType type = ModType::Patch;
  std::size_t index = 0;
  std::string name;
  bool enabled = false;
};

std::vector<ModEntry> LoadGameMods(const std::string& game_id, u16 revision);
Result SetGameModEnabled(const std::string& game_id, u16 revision, ModType type,
                         std::size_t index, bool enabled, std::string* error = nullptr);
Result DownloadGeckoCodes(const std::string& game_id, const std::string& game_tdb_id,
                          u16 revision, std::size_t* added, std::string* error = nullptr);

struct GCSaveEntry
{
  u8 directory_index = 0;
  std::string title;
  std::string game_code;
  u16 blocks = 0;
};

std::vector<GCSaveEntry> ListGCSaves(const std::string& card_path, std::string* error = nullptr);
Result ImportGCSave(const std::string& card_path, const std::string& save_path,
                    std::string* error = nullptr);
Result ExportGCSave(const std::string& card_path, u8 directory_index,
                    const std::string& destination, std::string* error = nullptr);
Result DeleteGCSave(const std::string& card_path, u8 directory_index,
                    std::string* error = nullptr);

struct WiiSaveEntry
{
  u64 title_id = 0;
  std::string name;
  std::string description;
};

std::vector<WiiSaveEntry> ListWiiSaves();
Result ImportWiiSave(const std::string& data_bin_path, bool overwrite,
                     std::string* error = nullptr);
Result ExportWiiSave(u64 title_id, const std::string& destination,
                     std::string* error = nullptr);
Result ExportAllWiiSaves(const std::string& destination, std::size_t* count,
                         std::string* error = nullptr);
Result DeleteWiiSave(u64 title_id, std::string* error = nullptr);

struct InstalledTitle
{
  u64 title_id = 0;
  std::string name;
  std::string game_id;
  std::string game_tdb_id;
  u16 revision = 0;
  DiscIO::Region region = DiscIO::Region::Unknown;
  bool system_title = false;
  bool bootable = false;
  // What it takes up in the Wii's memory, without its save
  u32 blocks = 0;
};

// with_blocks: also measures the titles that aren't the system's
std::vector<InstalledTitle> ListInstalledWiiTitles(bool with_blocks = false);

// The part of the Wii's memory that games and saves share, in the blocks that the Wii shows
struct WiiMemory
{
  static constexpr u32 TOTAL = 2176;
  u32 games = 0;
  u32 saves = 0;

  u32 Used() const { return games + saves; }
  u32 Free() const { return Used() < TOTAL ? TOTAL - Used() : 0; }
};

// What a WAD takes up once it is installed, or 0 when it can't be read
u32 GetWADBlocks(const std::string& wad_path);
// The installed and the WAD's title versions, when another version of the WAD's title is installed.
std::optional<std::pair<u16, u16>> GetReplacedTitleVersions(const std::string& wad_path);
// replace_other_version: the user agreed to replace another installed version.
Result InstallWAD(const std::string& wad_path, std::string* error = nullptr,
                  bool replace_other_version = false);
// True while a tool answers Dolphin's own questions with yes on this thread (for the alert handler).
bool AnswersQuestionsYes();
Result UninstallWiiTitle(u64 title_id, std::string* error = nullptr);

// Returns an empty string when no Wii Menu is installed.
std::string GetSystemMenuDescription();
// Returns false to cancel after the current title.
using SystemUpdateProgress = std::function<bool(std::size_t processed, std::size_t total)>;
Result OnlineSystemUpdate(const std::string& region, const SystemUpdateProgress& progress,
                          std::string* message);
Result DiscSystemUpdate(const std::string& image_path, const SystemUpdateProgress& progress,
                        std::string* message);

struct NANDStatus
{
  bool bad = false;
  std::size_t titles_to_remove = 0;
  WiiMemory memory;
};

NANDStatus CheckNAND();
Result BackupNAND(const std::string& destination, std::string* error = nullptr);
Result RepairNAND(std::string* error = nullptr);
Result ImportBootMiiNAND(const std::string& nand_path, const std::string& keys_path,
                         std::string* error = nullptr);

struct NANDCertificateSource
{
  std::string path;
  std::string keys_path;
};

Result ExtractNANDCertificates(const NANDCertificateSource& source,
                               std::string* error = nullptr);

struct WiiNetworkStatus
{
  bool network_config_present = false;
  bool client_certificate_present = false;
  bool client_private_key_present = false;
};

WiiNetworkStatus GetWiiNetworkStatus();
Result ResetWiiNetworkConfiguration(std::string* error = nullptr);

// Mods that are games of their own in the library
std::string GetModGamesDirectory();
Result AddModGame(const std::string& preset_path, const std::string& game_path,
                  const std::string& name, std::string* error = nullptr);
// A preset whose options are all off changes nothing, and a game doesn't start with it
bool HasRiivolutionPatches(const std::string& preset_path, const std::string& game_id, u16 revision,
                           u8 disc_number);
Result CreateRiivolutionPreset(
    const std::string& base_game_path, const std::string& game_id, u16 revision, u8 disc_number,
    const std::string& xml_path, const std::string& output_path,
    const std::function<bool(DiscIO::Riivolution::Disc&, std::string&)>& configure,
    std::string* error = nullptr);
}  // namespace DolphinSwitch::Tools
