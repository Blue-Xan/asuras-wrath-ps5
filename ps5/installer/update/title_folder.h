// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <string>

namespace recomp::update {

std::filesystem::path FindTitleFolder(const std::string& marker);

}  // namespace recomp::update
