// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#pragma once

namespace rex::system {
class KernelState;
}

namespace asura {

[[noreturn]] void LeaveTitle(const char* reason);
[[noreturn]] void LeaveTitleWithNotice(const char* reason, const char* notice);
void WaitForSaves(rex::system::KernelState* kernel);

}  // namespace asura
