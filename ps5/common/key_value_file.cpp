// SPDX-License-Identifier: GPL-3.0-only

#include "key_value_file.h"

#include <cstdlib>
#include <fstream>

namespace recomp {

KeyValues ParseKeyValues(std::istream& in) {
  KeyValues values;
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    if (const size_t equals = line.find('='); equals != std::string::npos) {
      values[line.substr(0, equals)] = line.substr(equals + 1);
    }
  }
  return values;
}

KeyValues ReadKeyValues(const std::filesystem::path& path) {
  std::ifstream in(path);
  return ParseKeyValues(in);
}

bool WriteKeyValues(const std::filesystem::path& path, const KeyValues& values,
                    Durability durability) {
  std::string text;
  for (const auto& [key, value] : values)
    text += key + '=' + value + '\n';
  return ReplaceFile(path, text.data(), text.size(), durability);
}

std::string TextValue(const KeyValues& values, const std::string& key) {
  const auto found = values.find(key);
  return found == values.end() ? std::string() : found->second;
}

uint64_t NumberValue(const KeyValues& values, const std::string& key) {
  return std::strtoull(TextValue(values, key).c_str(), nullptr, 10);
}

}  // namespace recomp
