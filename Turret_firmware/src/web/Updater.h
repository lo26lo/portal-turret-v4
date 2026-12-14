#pragma once

#include <Arduino.h>

class Actions;

// Firmware update from GitHub ("update check" / "update now", web page
// Maintenance). The CI publishes, on every tag, a release with turret2.bin,
// turret2_v2.bin and a manifest.json:
//   {"version":"v1.2","turret2":"https://...bin","turret2_v2":"https://...bin"}
// UPDATE_MANIFEST_URL (platformio.ini) points at the manifest of the latest
// release; the version is compared with FIRMWARE_VERSION (git describe at the
// tag), and the binary of this board is installed with HTTPUpdate.
// Needs the home network (Internet). TLS without certificate check: the
// turret cannot keep a root certificate bundle up to date for years; the
// binary comes from this project's own releases.
namespace Updater {
// Fetches the manifest and compares: "up to date (v1.2)", "update available:
// v1.3 (update now)", or why it could not check. Caches the result.
String Check();
// After a successful Check() that found a newer version. False (and why) otherwise.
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
