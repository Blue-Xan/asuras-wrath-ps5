// SPDX-License-Identifier: GPL-3.0-only
#include "version.h"

#include <array>
#include <charconv>
#include <compare>
#include <optional>
#include <string_view>

namespace recomp {
namespace {

constexpr std::string_view kBeta = "-beta.";
constexpr int kFinal = 1'000'000;

struct Version {
  std::array<int, 3> numbers{};
  int beta = kFinal;

  auto operator<=>(const Version&) const = default;
};

std::optional<int> TakeNumber(std::string_view& text) {
  int number = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
  if (error != std::errc() || number < 0 || number >= kFinal)
    return std::nullopt;
  text.remove_prefix(size_t(end - text.data()));
  return number;
}

std::optional<Version> Parse(std::string_view text) {
  Version version;
  for (size_t i = 0; i < version.numbers.size(); ++i) {
    if (i > 0) {
      if (!text.starts_with('.'))
        return std::nullopt;
      text.remove_prefix(1);
    }
    const auto number = TakeNumber(text);
    if (!number)
      return std::nullopt;
    version.numbers[i] = *number;
  }
  if (text.starts_with(kBeta)) {
    text.remove_prefix(kBeta.size());
    const auto beta = TakeNumber(text);
    if (!beta)
      return std::nullopt;
    version.beta = *beta;
  }
  return text.empty() ? std::optional(version) : std::nullopt;
}

}  // namespace

bool IsVersion(const std::string& text) {
  return Parse(text).has_value();
}

bool IsNewerVersion(const std::string& candidate, const std::string& current) {
  const auto offered = Parse(candidate), installed = Parse(current);
  return offered && installed && *offered > *installed;
}

std::string ReadableVersion(const std::string& version) {
  const size_t beta = version.find(kBeta);
  if (beta == std::string::npos)
    return version;
  return version.substr(0, beta) + " beta " + version.substr(beta + kBeta.size());
}

}  // namespace recomp
