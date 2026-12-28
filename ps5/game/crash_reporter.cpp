// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#include "crash_reporter.h"
#include "title_log.h"

#include <signal.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include <unistd.h>

#include <rex/exception_handler.h>

#include <ucontext.h>

extern "C" int pthread_getthreadid_np(void);

namespace asura::crash_reporter {
namespace {

constexpr size_t kMachineContextOffset = 0x40;
constexpr uint64_t kLargestCodeDistance = 0x20000000;
constexpr uint64_t kLargestHandlerDistance = 0x10000;
constexpr int kCrashExitCode = 100;

int CodeAnchor() {
  return 0;
}

void WriteText(const char* text) {
  title_log::Write(text, std::strlen(text));
}

const mcontext_t* MachineContext(void* signal_context) {
  return reinterpret_cast<const mcontext_t*>(static_cast<const uint8_t*>(signal_context) +
                                             kMachineContextOffset);
}

const uint64_t* InterruptedStack(const mcontext_t* machine, const uint64_t* handler_stack) {
  const uint64_t stack = uint64_t(machine->mc_rsp);
  const uint64_t own = reinterpret_cast<uint64_t>(handler_stack);
  const bool plausible = stack % 8 == 0 && stack > own && stack - own < kLargestHandlerDistance;
  return plausible ? reinterpret_cast<const uint64_t*>(stack) : nullptr;
}

int ReadableWords(const uint64_t* stack, int wanted) {
  constexpr uint64_t kPageSize = 0x4000;
  const uint64_t left = kPageSize - reinterpret_cast<uint64_t>(stack) % kPageSize;
  return int(std::min(uint64_t(wanted), left / sizeof(uint64_t)));
}

void WriteCodePointers(const uint64_t* stack, int words) {
  constexpr int kMostPrinted = 16;
  const uint64_t anchor = reinterpret_cast<uint64_t>(&CodeAnchor);
  const uint64_t low = anchor > kLargestCodeDistance ? anchor - kLargestCodeDistance : 0x1000;
  int printed = 0;
  for (int i = 0, end = ReadableWords(stack, words); i < end && printed < kMostPrinted; ++i) {
    if (stack[i] <= low || stack[i] >= anchor + kLargestCodeDistance)
      continue;
    WriteHex("  stack code pointer ", stack[i]);
    ++printed;
  }
}

void OnCrash(int signal_number, siginfo_t* info, void* context) {
  signal(SIGSYS, SIG_DFL);
  WriteText("CRASH\n");
  WriteHex("  signal ", uint64_t(signal_number));
  WriteHex("  fault address ", reinterpret_cast<uint64_t>(info->si_addr));
  WriteHex("  address of CodeAnchor ", reinterpret_cast<uint64_t>(&CodeAnchor));
  WriteThreadState(context);
  _exit(kCrashExitCode + signal_number);
}

bool OnUnhandledGuestFault(rex::arch::Exception* fault, void*) {
  WriteHex("FAULT at ", fault->pc());
  WriteHex("  address ", fault->fault_address());
  return false;
}

__attribute__((constructor(101))) void InstallBeforeOtherConstructors() {
  signal(SIGPIPE, SIG_IGN);
  title_log::Open();
  struct sigaction action{};
  action.sa_sigaction = OnCrash;
  action.sa_flags = SA_SIGINFO;
  sigemptyset(&action.sa_mask);
  for (const int signal_number : {SIGSEGV, SIGBUS, SIGILL, SIGABRT, SIGFPE, SIGSYS, SIGTRAP,
                                  SIGTERM, SIGHUP, SIGQUIT, SIGXFSZ}) {
    sigaction(signal_number, &action, nullptr);
  }
}

}  // namespace

void WriteHex(const char* label, uint64_t value) {
  char text[96];
  size_t length = 0;
  while (*label && length < sizeof text - 20)
    text[length++] = *label++;
  text[length++] = '0';
  text[length++] = 'x';
  for (int shift = 60; shift >= 0; shift -= 4) {
    text[length++] = "0123456789abcdef"[(value >> shift) & 0xF];
  }
  text[length++] = '\n';
  title_log::Write(text, length);
}

uint64_t InterruptedCode(void* signal_context, uint64_t* callers, size_t most) {
  constexpr int kMostWords = 1024;
  uint64_t local = 0;
  const mcontext_t* machine = MachineContext(signal_context);
  const uint64_t* stack = InterruptedStack(machine, &local);
  const uint64_t anchor = reinterpret_cast<uint64_t>(&CodeAnchor);
  const uint64_t low = anchor > kLargestCodeDistance ? anchor - kLargestCodeDistance : 0x1000;
  size_t found = 0;
  const int words = stack ? ReadableWords(stack, kMostWords) : 0;
  for (int i = 0; i < words && found < most; ++i) {
    if (stack[i] > low && stack[i] < anchor + kLargestCodeDistance)
      callers[found++] = stack[i];
  }
  return uint64_t(machine->mc_rip);
}

void WriteThreadState(void* signal_context) {
  constexpr int kInterruptedWords = 1024, kHandlerWords = 512;
  uint64_t local = 0;
  const mcontext_t* machine = MachineContext(signal_context);
  WriteHex("  thread ", uint64_t(pthread_getthreadid_np()));
  WriteHex("  instruction pointer ", uint64_t(machine->mc_rip));
  WriteHex("  stack pointer ", uint64_t(machine->mc_rsp));
  if (const uint64_t* stack = InterruptedStack(machine, &local)) {
    WriteCodePointers(stack, kInterruptedWords);
  } else {
    WriteText("  the registers are not where this firmware is expected to keep them\n");
    WriteCodePointers(&local, kHandlerWords);
  }
}

void ReportUnhandledGuestFaults() {
  rex::arch::ExceptionHandler::Install(&OnUnhandledGuestFault, nullptr);
}

}  // namespace asura::crash_reporter
