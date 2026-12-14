#pragma once

// Firmware versions for the update from GitHub (web/Updater). No Arduino here:
// tested natively (test/test_logic).
//
// A release is a tag "vMAJOR.MINOR" or "vMAJOR.MINOR.PATCH" (release.yml runs
// on every tag v*). The firmware's own version is `git describe --tags --dirty
// --always` (scripts/git_version.py): the tag itself ("v1.2"), a build after
// it ("v1.2-3-g7a20d46", 3 commits later), possibly "-dirty", or only a short
// hash when the clone has no tag at all.
#include <stddef.h>

namespace logic {

struct Version {
  bool valid = false;
  long major = 0, minor = 0, patch = 0;
  long ahead = 0; // commits after the tag (git describe), 0 for a release
};

namespace detail {
// Reads digits into `value`; false if there are none or too many.
inline bool ReadNumber(const char *&p, long &value) {
  if (*p < '0' || *p > '9') {
    return false;
  }
  value = 0;
  int digits = 0;
  while (*p >= '0' && *p <= '9') {
    if (++digits > 6) {
      return false;
    }
    value = value * 10 + (*p - '0');
    ++p;
  }
  return true;
}

inline bool StartsWith(const char *text, const char *prefix) {
  while (*prefix) {
    if (*text++ != *prefix++) {
      return false;
    }
  }
  return true;
}

// "vMAJOR.MINOR[.PATCH]"; `p` is left after it.
inline bool ReadTag(const char *&p, Version &v) {
  if (*p != 'v') {
    return false;
  }
  ++p;
  if (!ReadNumber(p, v.major) || *p != '.') {
    return false;
  }
  ++p;
  if (!ReadNumber(p, v.minor)) {
    return false;
  }
  if (*p == '.') {
    ++p;
    if (!ReadNumber(p, v.patch)) {
      return false;
    }
  }
  return true;
}
} // namespace detail

// A release tag, nothing after it.
inline Version ParseRelease(const char *text) {
  Version v;
  const char *p = text;
  v.valid = text != nullptr && detail::ReadTag(p, v) && *p == '\0';
  return v;
}

// The firmware's git describe: a tag, then optionally "-N-g<hex>" and "-dirty".
inline Version ParseFirmware(const char *text) {
  Version v;
  const char *p = text;
  if (text == nullptr || !detail::ReadTag(p, v)) {
    return Version();
  }
  if (*p == '-' && p[1] >= '0' && p[1] <= '9') {
    ++p;
    if (!detail::ReadNumber(p, v.ahead) || !detail::StartsWith(p, "-g")) {
      return Version();
    }
    p += 2;
    const char *hash = p;
    while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f')) {
      ++p;
    }
    if (p == hash) {
      return Version();
    }
  }
  if (detail::StartsWith(p, "-dirty")) {
    p += 6;
  }
  v.valid = *p == '\0';
  return v;
}

enum class ReleaseOrder {
  Newer,      // the release is newer than this firmware: offer it
  Same,       // this firmware is that release (local changes ignored)
  Older,      // this firmware is newer than the release: never offer it
  Unknown,    // this firmware has no release tag (hash only): cannot compare
  BadRelease, // the manifest's version is not a release tag: refuse
};

inline ReleaseOrder CompareRelease(const char *firmware, const char *release) {
  Version r = ParseRelease(release);
  if (!r.valid) {
    return ReleaseOrder::BadRelease;
  }
  Version f = ParseFirmware(firmware);
  if (!f.valid) {
    return ReleaseOrder::Unknown;
  }
  const long fv[] = {f.major, f.minor, f.patch};
  const long rv[] = {r.major, r.minor, r.patch};
  for (int i = 0; i < 3; ++i) {
    if (rv[i] != fv[i]) {
      return rv[i] > fv[i] ? ReleaseOrder::Newer : ReleaseOrder::Older;
    }
  }
  // Same tag: a build made after it already contains the release.
  return f.ahead > 0 ? ReleaseOrder::Older : ReleaseOrder::Same;
}

} // namespace logic
