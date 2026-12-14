#pragma once

#include <Arduino.h>

class Actions;

// Firmware update from GitHub ("update check" / "update now", web page
// Maintenance). The CI publishes, on every tag, a release with turret2.bin,
// turret2_v2.bin and a manifest.json:
//   {"version":"v1.2","turret2":"https://...bin","turret2_v2":"https://...bin"}
// UPDATE_REPOSITORY_URL (platformio.ini) names the repository; the manifest of
// its latest release gives the version, compared with FIRMWARE_VERSION (git
// describe) by logic::CompareRelease: only a newer release is offered (or any
// release when this firmware has no tag), never an older one. The binary is
// downloaded from <repository>/releases/download/<version>/<board>.bin, built
// here; the manifest must give exactly that address.
// Needs the home network (Internet). TLS is checked against the Mozilla root
// certificates built into the firmware (scripts/embed_certs.py, certs/): if
// GitHub ever moves to a root this firmware does not know, the check fails
// with a TLS error and a newer firmware must be installed by file or USB.
// The binaries themselves are not signed (docs/BUG_TRACKER.md, F02).
namespace Updater {
// Fetches the manifest and compares: "up to date (v1.2)", "update available:
// v1.3 (update now)", or why it could not check. Caches the result.
String Check();
// After a successful Check() that found a release to install. False (and why) otherwise.
bool CanInstall(String &refused);
// Shuts the turret down (Actions::ShutdownForRestart), downloads and installs
// the binary found by Check(), then restarts. Returns only on failure, after
// logging why, and restarts too (the turret is already shut down).
String Install(Actions &actions);
// Last result of Check(), for /api/status ("" before any check).
const String &LastResult();
bool IsAvailable();
const char *BinaryName(); // "turret2.bin" or "turret2_v2.bin"
} // namespace Updater
