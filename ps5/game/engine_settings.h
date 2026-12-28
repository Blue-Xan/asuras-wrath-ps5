// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#pragma once

#include "game_settings.h"

namespace rex {
class Runtime;
}

namespace asura {

int DisplayHeight();
void ApplyConsoleDefaults(const GameSettings& settings);
void ApplyWhilePlaying(const GameSettings& settings);
void ApplyBeforeStart(const GameSettings& settings);
void ReplaceGameFiles(rex::Runtime* runtime, const GameSettings& settings);

}  // namespace asura
