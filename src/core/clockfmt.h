#pragma once
#include <cstdlib>
#include <cstring>

// AM/PM in the North American time zones, 24-hour clock everywhere else. With no TZ set, AM/PM as before.
inline bool use12hClock() {
  const char *tz = getenv("TZ");
  if (!tz || !*tz) return true;
  static const char *const zones[] = {"EST5", "CST6", "MST7", "PST8", "AKST9", "HST10", "AST4", "NST3"};
  for (const char *z : zones)
    if (strncmp(tz, z, strlen(z)) == 0) return true;
  return false;
}
