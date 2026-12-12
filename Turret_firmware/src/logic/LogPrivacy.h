#pragma once

#include <ctype.h>
#include <string.h>
#include <strings.h>

namespace logic {
// Redact every setting value before any output, including unknown or rejected
// settings. The original command must never reach the RAM or RTC log buffers.
inline int LogPrefixLength(const char *line) {
  const char *p = line;
  while (isspace((unsigned char)*p)) {
    ++p;
  }
  if (strncasecmp(p, "set", 3) != 0 || !isspace((unsigned char)p[3])) {
    return (int)strlen(line);
  }
  p += 3;
  while (isspace((unsigned char)*p)) {
    ++p;
  }
  while (*p && !isspace((unsigned char)*p)) {
    ++p;
  }
  return (int)(p - line);
}
} // namespace logic
