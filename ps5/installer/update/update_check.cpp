// SPDX-License-Identifier: GPL-3.0-only
#include "common/install_protocol.h"
#include "common/key_value_file.h"
#include "common/version.h"
#include "https_client.h"
#include "updates.h"

#include <chrono>
#include <sstream>
#include <string>

namespace recomp::update {
namespace fs = std::filesystem;
namespace keys = install::update;
namespace {

constexpr size_t kLargestFeed = 64u << 10;
constexpr auto kLongestCheck = std::chrono::seconds(30);

std::string ReadFeed(const std::string& address, std::string* feed) {
  const auto deadline = std::chrono::steady_clock::now() + kLongestCheck;
  Transfer transfer;
  transfer.address = address;
  transfer.stopped = [deadline] { return std::chrono::steady_clock::now() > deadline; };
  transfer.begin = [](const Response&) { return true; };
  transfer.receive = [feed](const uint8_t* data, size_t size) {
    feed->append(reinterpret_cast<const char*>(data), size);
    return feed->size() <= kLargestFeed;
  };
  switch (Fetch(transfer)) {
    case Outcome::kComplete:
      return {};
    case Outcome::kNotTrusted:
      return "GitHub's certificate was not accepted. Check the console's date and time.";
    case Outcome::kRefused:
      return "The list of versions was not found on GitHub.";
    default:
      return "GitHub could not be reached. Check the console's internet connection.";
  }
}

bool IsSha256(const std::string& text) {
  constexpr size_t kLength = 64;
  return text.size() == kLength && text.find_first_not_of("0123456789abcdef") == std::string::npos;
}

}  // namespace

void AnswerUpdateRequest(const fs::path& folder) {
  const fs::path request_file = folder / install::kUpdateRequestFile;
  fs::path taken = request_file;
  taken += ".taken";
  std::error_code error;
  fs::rename(request_file, taken, error);
  if (error)
    return;
  const KeyValues request = ReadKeyValues(taken);
  fs::remove(taken, error);

  std::string text;
  std::string problem = ReadFeed(TextValue(request, keys::kFeed), &text);
  std::istringstream lines(text);
  KeyValues offer = ParseKeyValues(lines);
  if (problem.empty() &&
      (!IsVersion(TextValue(offer, keys::kVersion)) || !IsSha256(TextValue(offer, keys::kSha256)) ||
       NumberValue(offer, keys::kSize) == 0)) {
    problem = "The list of versions on GitHub could not be read.";
  }
  if (!problem.empty())
    offer.clear();
  offer[install::status::kProblem] = problem;
  offer[install::job::kId] = TextValue(request, install::job::kId);
  WriteKeyValues(folder / install::kUpdateOfferFile, offer);
}

}  // namespace recomp::update
