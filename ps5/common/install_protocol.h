// SPDX-License-Identifier: GPL-3.0-only
#pragma once

namespace recomp::install {

inline constexpr const char* kJobFile = "job";
inline constexpr const char* kStatusFile = "status";
inline constexpr const char* kCancelFile = "cancel";
inline constexpr const char* kLockFile = "lock";
inline constexpr const char* kUpdateRequestFile = "update_request";
inline constexpr const char* kUpdateOfferFile = "update_offer";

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
inline constexpr const char* kTask = "task";
inline constexpr const char* kTitleProcess = "title_process";
inline constexpr const char* kTitleMarker = "title_marker";
inline constexpr const char* kHighRefresh = "high_refresh";
}  // namespace job

namespace task {
inline constexpr const char* kDownloadUpdate = "download_update";
inline constexpr const char* kApplyUpdate = "apply_update";
inline constexpr const char* kRemoveUpdate = "remove_update";
}  // namespace task

namespace update {
inline constexpr const char* kFeed = "feed";
inline constexpr const char* kVersion = "version";
inline constexpr const char* kAddress = "address";
inline constexpr const char* kSize = "size";
inline constexpr const char* kSha256 = "sha256";
inline constexpr const char* kNotePrefix = "note_";
inline constexpr const char* kStage = "stage";
inline constexpr const char* kReady = "ready";
inline constexpr const char* kApplying = "applying";
inline constexpr const char* kApplied = "applied";
inline constexpr const char* kFolder = "update";
inline constexpr const char* kStageFile = "stage";
inline constexpr const char* kMarkerFile = "update.id";
}  // namespace update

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
