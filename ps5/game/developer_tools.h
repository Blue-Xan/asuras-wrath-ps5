// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#pragma once

#include <atomic>
#include <filesystem>
#include <functional>

namespace rex::system {
class KernelState;
}

namespace asura::developer {

int WaitForLogViewer();
void EnableFrameCaptures(const std::filesystem::path& folder);
void ReadEnvironmentFile(const std::filesystem::path& file);
bool Flag(const char* name);
void MonitorGame(rex::system::KernelState* kernel, const std::atomic<bool>& game_ended,
                 std::function<void()> stop_game);

}  // namespace asura::developer
