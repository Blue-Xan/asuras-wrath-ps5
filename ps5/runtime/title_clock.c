// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#include <stdatomic.h>
#include <stdint.h>
#include <time.h>

#include <sys/types.h>

int sceKernelClockGettime(int clock_id, struct timespec* value);

static uint64_t read_cycle_counter(void) {
  uint32_t low, high;
  __asm__ volatile("rdtsc" : "=a"(low), "=d"(high));
  return ((uint64_t)high << 32) | low;
}

static uint64_t system_monotonic_ns(void) {
  struct timespec value;
  if (sceKernelClockGettime(CLOCK_MONOTONIC, &value) != 0) {
    return 0;
  }
  return (uint64_t)value.tv_sec * 1000000000u + (uint64_t)value.tv_nsec;
}

enum { kClockUnset, kClockStarting, kClockReady, kClockSystemOnly };
static _Atomic int clock_state = kClockUnset;
static _Atomic uint64_t clock_version;
static atomic_flag clock_updating = ATOMIC_FLAG_INIT;
static uint64_t clock_cycles0, clock_ns0;
static uint64_t clock_first_cycles, clock_first_ns;
static uint64_t clock_ns_per_cycle;
static uint64_t clock_resync_cycles;
static _Atomic uint64_t clock_last_ns;

static void clock_start(void) {
  const uint64_t ns0 = system_monotonic_ns();
  const uint64_t cycles0 = read_cycle_counter();
  uint64_t ns1 = ns0, cycles1 = cycles0;
  while (ns0 && ns1 && ns1 - ns0 < 5000000u) {
    ns1 = system_monotonic_ns();
    cycles1 = read_cycle_counter();
  }
  const uint64_t cycles = cycles1 - cycles0;
  if (!ns0 || !ns1 || cycles < 500000u || cycles > 50000000u) {
    atomic_store(&clock_state, kClockSystemOnly);
    return;
  }
  clock_first_cycles = cycles0;
  clock_first_ns = ns0;
  clock_cycles0 = cycles1;
  clock_ns0 = ns1;
  clock_ns_per_cycle = (uint64_t)((((unsigned __int128)(ns1 - ns0)) << 32) / cycles);
  clock_resync_cycles = cycles * 20u;
  atomic_store(&clock_last_ns, ns1);
  atomic_store(&clock_state, kClockReady);
}

static uint64_t clock_monotonic_ns(void) {
  uint64_t cycles0, ns0, ns_per_cycle, version;
  do {
    version = atomic_load(&clock_version);
    cycles0 = clock_cycles0;
    ns0 = clock_ns0;
    ns_per_cycle = clock_ns_per_cycle;
  } while ((version & 1u) || atomic_load(&clock_version) != version);
  const uint64_t elapsed = read_cycle_counter() - cycles0;
  uint64_t ns = ns0 + (uint64_t)(((unsigned __int128)elapsed * ns_per_cycle) >> 32);
  if (elapsed > clock_resync_cycles) {
    if (!atomic_flag_test_and_set(&clock_updating)) {
      const uint64_t real = system_monotonic_ns();
      const uint64_t cycles = read_cycle_counter();
      if (real) {
        uint64_t rate = ns_per_cycle;
        if (cycles > clock_first_cycles && real > clock_first_ns) {
          const uint64_t whole_run =
              (uint64_t)((((unsigned __int128)(real - clock_first_ns)) << 32) /
                         (cycles - clock_first_cycles));
          const uint64_t difference = whole_run > rate ? whole_run - rate : rate - whole_run;
          if (difference < rate / 100) {
            rate = whole_run;
          } else {
            clock_first_cycles = cycles;
            clock_first_ns = real;
          }
        } else {
          clock_first_cycles = cycles;
          clock_first_ns = real;
        }
        atomic_fetch_add(&clock_version, 1);
        clock_cycles0 = cycles;
        clock_ns0 = real;
        clock_ns_per_cycle = rate;
        atomic_fetch_add(&clock_version, 1);
        ns = real;
      }
      atomic_flag_clear(&clock_updating);
    } else if (elapsed > clock_resync_cycles * 10) {
      const uint64_t real = system_monotonic_ns();
      if (real) {
        ns = real;
      }
    }
  }
  uint64_t last = atomic_load(&clock_last_ns);
  while (ns > last && !atomic_compare_exchange_weak(&clock_last_ns, &last, ns)) {}
  return ns > last ? ns : last;
}

int title_clock_gettime(clockid_t clock_id, struct timespec* value) {
  if (value && (clock_id == CLOCK_MONOTONIC || clock_id == CLOCK_MONOTONIC_PRECISE ||
                clock_id == CLOCK_MONOTONIC_FAST)) {
    int state = atomic_load(&clock_state);
    if (state == kClockUnset) {
      int expected = kClockUnset;
      if (atomic_compare_exchange_strong(&clock_state, &expected, kClockStarting)) {
        clock_start();
      }
      state = atomic_load(&clock_state);
    }
    if (state == kClockReady) {
      const uint64_t ns = clock_monotonic_ns();
      value->tv_sec = (time_t)(ns / 1000000000u);
      value->tv_nsec = (long)(ns % 1000000000u);
      return 0;
    }
  }
  return sceKernelClockGettime(clock_id, value) == 0 ? 0 : -1;
}
