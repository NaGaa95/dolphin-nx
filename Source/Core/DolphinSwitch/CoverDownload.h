// Copyright 2026 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <atomic>
#include <string>
#include <vector>

namespace DolphinSwitch::CoverDownload
{
enum class Result
{
  Ok,
  NoKey,
  NetworkError,
  NotFound,
  Error,
  Cancelled,
};

struct GameResult
{
  long id = 0;
  std::string name;
};

struct Artwork
{
  std::string url;
  std::string thumbnail_url;
  int width = 0;
  int height = 0;
};

// The requests take their time and don't overlap; cancel ends them.
bool Initialize();
void Shutdown();
Result SearchGames(const std::string& api_key, const std::string& title,
                   std::vector<GameResult>* results, const std::atomic_bool* cancel = nullptr);
Result FetchArtwork(const std::string& api_key, long game_id, std::vector<Artwork>* artwork,
                    const std::atomic_bool* cancel = nullptr);
Result FetchBackgrounds(const std::string& api_key, long game_id, std::vector<Artwork>* artwork,
                        const std::atomic_bool* cancel = nullptr);
Result FetchIcons(const std::string& api_key, long game_id, std::vector<Artwork>* artwork,
                  const std::atomic_bool* cancel = nullptr);
Result DownloadImage(const std::string& url, const std::string& output_path,
                     const std::atomic_bool* cancel = nullptr);

// The portrait cover of the closest match, and which game that was.
Result DownloadBestCover(const std::string& api_key, const std::string& title,
                         const std::string& output_path, long* game_id,
                         const std::atomic_bool* cancel = nullptr);
const char* ResultMessage(Result result);
}  // namespace DolphinSwitch::CoverDownload
