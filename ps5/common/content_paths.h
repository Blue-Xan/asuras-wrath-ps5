// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace asura {

inline constexpr uint32_t kTitleId = 0x43430817;
inline constexpr const char* kTitleFolder = "43430817";
inline constexpr const char* kSharedProfileFolder = "0000000000000000";
inline constexpr const char* kSavedGameFolder = "00000001";
inline constexpr const char* kAddOnFolder = "00000002";

inline std::filesystem::path AddOnPath(const std::filesystem::path& user,
                                       const std::string& package) {
  return user / kSharedProfileFolder / kTitleFolder / kAddOnFolder / package;
}

inline std::filesystem::path AddOnHeaderPath(const std::filesystem::path& user,
                                             const std::string& package) {
  return user / kSharedProfileFolder / kTitleFolder / "Headers" / kAddOnFolder /
         (package + ".header");
}

}  // namespace asura
