// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>

namespace recomp {

bool IsVersion(const std::string& text);
bool IsNewerVersion(const std::string& candidate, const std::string& current);
std::string ReadableVersion(const std::string& version);

}  // namespace recomp
