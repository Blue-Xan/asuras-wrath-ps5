// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#pragma once

#include <cstddef>
#include <cstdint>

namespace asura::crash_reporter {

void ReportUnhandledGuestFaults();
void WriteThreadState(void* signal_context);
uint64_t InterruptedCode(void* signal_context, uint64_t* callers, size_t most);
void WriteHex(const char* label, uint64_t value);

}  // namespace asura::crash_reporter
