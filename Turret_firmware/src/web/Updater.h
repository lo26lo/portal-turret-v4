#pragma once

#include <Arduino.h>

// Keep the status and console contract without fetching unauthenticated releases.
namespace Updater {
const String &LastResult();
bool IsAvailable();
} // namespace Updater
