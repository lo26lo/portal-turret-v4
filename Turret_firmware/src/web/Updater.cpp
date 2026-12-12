#include "Updater.h"

namespace Updater {
const String &LastResult() {
  static const String message("GitHub updates disabled: release signatures cannot be verified");
  return message;
}

bool IsAvailable() {
  return false;
}
} // namespace Updater
