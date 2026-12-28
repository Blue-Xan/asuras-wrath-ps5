// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "file_io.h"

#include <cstdint>
#include <filesystem>
#include <istream>
#include <map>
#include <string>

namespace recomp {

using KeyValues = std::map<std::string, std::string>;

KeyValues ParseKeyValues(std::istream& in);
KeyValues ReadKeyValues(const std::filesystem::path& path);
bool WriteKeyValues(const std::filesystem::path& path, const KeyValues& values,
                    Durability durability = Durability::kFlushed);

std::string TextValue(const KeyValues& values, const std::string& key);
uint64_t NumberValue(const KeyValues& values, const std::string& key);

}  // namespace recomp
