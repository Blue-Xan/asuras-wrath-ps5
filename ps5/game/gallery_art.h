// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "game_library.h"
#include "shell/start_screen.h"
#include "shell/upscaler.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace asura {

class GalleryArt {
 public:
  GalleryArt(GameLibrary library, std::filesystem::path upscaler_weights);
  ~GalleryArt();

  std::optional<recomp::shell::NamedPicture> Next();
  void Stop();
  void SetPaused(bool paused);

 private:
  void Run();
  bool WaitForGame();
  bool WaitBeforeRetry();
  std::vector<uint8_t> ReadPackage(const std::string& path);
  recomp::shell::Pixels MakePicture(const std::string& package, int shift_right);

  GameLibrary library_;
  std::filesystem::path weights_file_;
  recomp::shell::Upscaler upscaler_;
  std::atomic<bool> stop_{false};
  bool paused_ = false;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::deque<recomp::shell::NamedPicture> ready_;
  std::thread worker_;
};

}  // namespace asura
