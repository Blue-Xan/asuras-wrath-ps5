// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>

namespace recomp {

bool RequestHighRefresh(const std::filesystem::path& title_description, bool wanted);

}  // namespace recomp
