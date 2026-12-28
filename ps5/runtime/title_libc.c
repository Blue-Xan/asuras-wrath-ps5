// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#include <errno.h>
#include <stddef.h>
#include <time.h>

#include <sys/types.h>
#include <unistd.h>

int mkstemps(char* template_name, int suffix_length);

int title_isatty(int descriptor) {
  (void)descriptor;
  errno = ENOTTY;
  return 0;
}

int title_link(const char* existing, const char* created) {
  (void)existing;
  (void)created;
  errno = ENOSYS;
  return -1;
}

int title_symlink(const char* target, const char* created) {
  (void)target;
  (void)created;
  errno = ENOSYS;
  return -1;
}

ssize_t title_readlink(const char* path, char* buffer, size_t size) {
  (void)path;
  (void)buffer;
  (void)size;
  errno = EINVAL;
  return -1;
}

long title_pathconf(const char* path, int name) {
  (void)path;
  switch (name) {
    case _PC_NAME_MAX:
      return 255;
    case _PC_PATH_MAX:
      return 1024;
    default:
      errno = EINVAL;
      return -1;
  }
}

int title_mkstemp(char* template_name) {
  return mkstemps(template_name, 0);
}

int title_getresuid(uid_t* real, uid_t* effective, uid_t* saved) {
  const uid_t id = getuid();
  if (real)
    *real = id;
  if (effective)
    *effective = id;
  if (saved)
    *saved = id;
  return 0;
}

int title_getresgid(gid_t* real, gid_t* effective, gid_t* saved) {
  const gid_t id = getgid();
  if (real)
    *real = id;
  if (effective)
    *effective = id;
  if (saved)
    *saved = id;
  return 0;
}

time_t title_timegm(struct tm* value) {
  long year = value->tm_year + 1900L;
  long month = value->tm_mon + 1L;
  if (month <= 2) {
    year -= 1;
    month += 12;
  }
  const long era = (year >= 0 ? year : year - 399) / 400;
  const long year_of_era = year - era * 400;
  const long day_of_year = (153 * (month - 3) + 2) / 5 + value->tm_mday - 1;
  const long day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
  const long days = era * 146097 + day_of_era - 719468;
  return (time_t)days * 86400 + value->tm_hour * 3600L + value->tm_min * 60L + value->tm_sec;
}
