// SPDX-License-Identifier: GPL-3.0-only
#include "common/file_io.h"
#include "display_request.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace asura {

bool RequestHighRefresh(const std::filesystem::path& title_description, bool wanted) {
  constexpr std::string_view kKey = "\"attribute3\"", kDigits = "0123456789";
  constexpr const char* kHighRefresh = "524352";
  const std::vector<uint8_t> bytes = recomp::ReadWholeFile(title_description);
  std::string text(bytes.begin(), bytes.end());

  const size_t key = text.find(kKey);
  if (key == std::string::npos || text.find(kKey, key + 1) != std::string::npos)
    return false;
  const size_t colon = text.find_first_not_of(" \t\r\n", key + kKey.size());
  if (colon == std::string::npos || text[colon] != ':')
    return false;
  const size_t value = text.find_first_not_of(" \t\r\n", colon + 1);
  const size_t end = text.find_first_not_of(kDigits, value);
  if (value == std::string::npos || end == std::string::npos || end == value)
    return false;
  const auto open = std::count(text.begin(), text.end(), '{');
  if (open == 0 || open != std::count(text.begin(), text.end(), '}'))
    return false;

  const std::string request = wanted ? kHighRefresh : "0";
  if (text.compare(value, end - value, request) == 0)
    return true;
  text.replace(value, end - value, request);
  return recomp::ReplaceFile(title_description, text.data(), text.size());
}

}  // namespace asura
