// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "install_job.h"

namespace asura::install {

void InstallGame(recomp::install::InstallJob& job);
void InstallAddOn(recomp::install::InstallJob& job);
void DeleteSources(recomp::install::InstallJob& job);

}  // namespace asura::install
