// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <map>
#include <string>

#include <imgui.h>

namespace recomp::shell {

struct Theme {
  std::filesystem::path folder;
  std::string name;
  std::string text_font = "text.ttf";
  std::string bold_font = "bold.ttf";
  ImU32 ink = IM_COL32(255, 244, 226, 255);
  ImU32 quiet = IM_COL32(214, 190, 172, 255);
  ImU32 accent = IM_COL32(255, 176, 58, 255);
  ImU32 glass = IM_COL32(18, 18, 18, 255);
  ImU32 rim = IM_COL32(255, 255, 255, 255);
  float cut = 0;
  std::string brand;
  std::string reflection;
  std::string original;
  std::string result;
  ImU32 shade = IM_COL32(14, 3, 3, 255);
  float embers = 1;
  std::map<std::string, std::string> pictures;

  bool Load(const std::filesystem::path& from, std::string* error);
};

ImU32 WithAlpha(ImU32 color, float alpha);

}  // namespace recomp::shell
