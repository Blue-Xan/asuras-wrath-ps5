// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "installer/install_job.h"

#include <filesystem>

namespace recomp::update {

void AnswerUpdateRequest(const std::filesystem::path& folder);
void DownloadUpdate(install::InstallJob& job);
void ApplyUpdate(install::InstallJob& job);
void RemoveUpdate(install::InstallJob& job);

std::filesystem::path UpdateFolder(const install::InstallJob& job);

}  // namespace recomp::update
