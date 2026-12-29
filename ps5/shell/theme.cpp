// SPDX-License-Identifier: GPL-3.0-only
#include "easing.h"
#include "common/file_io.h"
#include "theme.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include <rex/logging.h>

namespace recomp::shell {
namespace {

constexpr std::string_view kPicturePrefix = "picture.";

std::string Trim(const std::string& text) {
  constexpr const char* kBlank = " \t\r";
  const size_t first = text.find_first_not_of(kBlank);
  if (first == std::string::npos)
    return {};
  return text.substr(first, text.find_last_not_of(kBlank) - first + 1);
}

bool ParseColor(const std::string& text, ImU32* color) {
  if (text.size() != 7 || text[0] != '#')
    return false;
  char* end = nullptr;
  const unsigned long rgb = std::strtoul(text.c_str() + 1, &end, 16);
  if (*end)
    return false;
  *color = IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255);
  return true;
}

bool SetField(Theme& theme, const std::string& key, const std::string& value) {
  const std::map<std::string, ImU32*> colors = {{"ink", &theme.ink},
                                                {"quiet", &theme.quiet},
                                                {"accent", &theme.accent},
                                                {"glass", &theme.glass},
                                                {"rim", &theme.rim},
                                                {"shade", &theme.shade}};
  const std::map<std::string, std::string*> texts = {
      {"name", &theme.name}, {"brand", &theme.brand},
      {"reflection", &theme.reflection}, {"original", &theme.original}, {"result", &theme.result},
      {"text_font", &theme.text_font}, {"bold_font", &theme.bold_font}};
  if (const auto color = colors.find(key); color != colors.end()) {
    return ParseColor(value, color->second);
  }
  if (const auto text = texts.find(key); text != texts.end()) {
    *text->second = value;
    return true;
  }
  if (key == "cut") {
    theme.cut = std::clamp(std::strtof(value.c_str(), nullptr), -108.0f, 108.0f);
    return true;
  }
  if (key == "embers") {
    theme.embers = std::clamp(std::strtof(value.c_str(), nullptr), 0.0f, 4.0f);
    return true;
  }
  if (key.starts_with(kPicturePrefix)) {
    theme.pictures[key.substr(kPicturePrefix.size())] = value;
    return true;
  }
  return false;
}

}  // namespace

bool Theme::Load(const std::filesystem::path& from, std::string* error) {
  folder = from;
  const auto data = ReadWholeFile(from / "theme.ini");
  if (data.empty()) {
    *error = "no theme.ini in " + from.string();
    return false;
  }
  std::istringstream in(std::string(data.begin(), data.end()));
  for (std::string line; std::getline(in, line);) {
    line = Trim(line);
    if (line.empty() || line[0] == ';')
      continue;
    const size_t equals = line.find('=');
    if (equals == std::string::npos ||
        !SetField(*this, Trim(line.substr(0, equals)), Trim(line.substr(equals + 1)))) {
      REXLOG_WARN("theme.ini: line not understood: {}", line);
    }
  }
  if (name.empty()) {
    *error = "theme.ini has no name";
    return false;
  }
  return true;
}

ImU32 WithAlpha(ImU32 color, float alpha) {
  const float current = float((color >> IM_COL32_A_SHIFT) & 0xFF);
  const ImU32 scaled = ImU32(current * Clamp01(alpha) + 0.5f);
  return (color & ~IM_COL32_A_MASK) | (scaled << IM_COL32_A_SHIFT);
}

}  // namespace recomp::shell
