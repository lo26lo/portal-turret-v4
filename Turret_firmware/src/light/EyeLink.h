#pragma once

#include <Arduino.h>

#include "sensors/Radar.h"
#include "settings/Settings.h"

// AMOLED eye in place of the LED ring (setting EyeLink, off by default): a
// second board that follows the target with its pupil. It reads LD2450 frames,
// sent on the TX line of the radar UART (J5 pin 2), which the firmware does
// not use otherwise. That wire goes to the eye INSTEAD of the radar's RX pin.
// Wiring: README, "AMOLED eye".
class EyeLink {
public:
  void ApplySettings(const Settings &settings);
  // Every loop, after the state machine. showTargets false (power fault) =
  // the eye is told that nobody is there. noisy: the turret speaks, fires or
  // moves, the eye must not react to what its microphone hears.
  // v2: the TX line is released while the LED rail, which feeds the eye, is off.
  void Update(Radar &radar, ulong now, bool showTargets, bool noisy);

  bool IsEnabled() const { return enabled; }
  uint32_t GetFrameCount() const { return frames; }

private:
  bool enabled = false;
  uint32_t frames = 0;
  uint32_t lastRadarFrame = 0;
  bool lastNoisy = false;
  ulong lastSentAt = 0;
};
