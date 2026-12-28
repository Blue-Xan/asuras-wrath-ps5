// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>

namespace asura {

bool SendToElfLoader(const std::filesystem::path& payload);

}  // namespace asura
