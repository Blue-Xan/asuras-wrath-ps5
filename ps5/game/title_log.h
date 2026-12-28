// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#pragma once

#include <cstddef>
#include <memory>

#include <spdlog/sinks/sink.h>

namespace asura::title_log {

void Open();
void Write(const char* text, size_t size);
void Line(const char* format, ...) __attribute__((format(printf, 1, 2)));
void RedirectStandardError();
std::shared_ptr<spdlog::sinks::sink> MakeSink();

}  // namespace asura::title_log
