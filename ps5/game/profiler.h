// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <filesystem>

namespace rex::system {
class KernelState;
}

namespace asura::profiler {

void Record(rex::system::KernelState* kernel, const std::filesystem::path& file,
            const std::atomic<bool>& stop);

}  // namespace asura::profiler
