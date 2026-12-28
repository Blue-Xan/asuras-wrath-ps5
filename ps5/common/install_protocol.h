// SPDX-License-Identifier: GPL-3.0-only
#pragma once

namespace recomp::install {

inline constexpr const char* kJobFile = "job";
inline constexpr const char* kStatusFile = "status";
inline constexpr const char* kCancelFile = "cancel";
inline constexpr const char* kLockFile = "lock";

namespace job {
inline constexpr const char* kId = "id";
inline constexpr const char* kTitle = "title";
inline constexpr const char* kDiscImage = "disc_image";
inline constexpr const char* kReference = "reference";
inline constexpr const char* kGameFolder = "game_folder";
inline constexpr const char* kPackage = "package";
inline constexpr const char* kUserFolder = "user_folder";
inline constexpr const char* kDeleteCount = "delete_count";
inline constexpr const char* kDeletePrefix = "delete_";
}  // namespace job

namespace status {
inline constexpr const char* kId = "id";
inline constexpr const char* kTitle = "title";
inline constexpr const char* kState = "state";
inline constexpr const char* kHeartbeat = "heartbeat";
inline constexpr const char* kBytesDone = "bytes_done";
inline constexpr const char* kBytesTotal = "bytes_total";
inline constexpr const char* kBytesPerSecond = "bytes_per_second";
inline constexpr const char* kProblem = "problem";
}  // namespace status

namespace state {
inline constexpr const char* kCopying = "copying";
inline constexpr const char* kFinishing = "finishing";
inline constexpr const char* kDone = "done";
inline constexpr const char* kCancelled = "cancelled";
inline constexpr const char* kFailed = "failed";
}  // namespace state

}  // namespace recomp::install
