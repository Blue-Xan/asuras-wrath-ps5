// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace recomp {

std::string AddOnPackageName(const std::filesystem::path& file, uint32_t title_id);

}  // namespace recomp
