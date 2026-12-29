#pragma once

#include <Arduino.h>
#include <FastLED.h>

#include "logic/EyeLogic.h"
#include "settings/Settings.h"

class Light {
public:
  // Boot step 2: registers the strips and sends a black frame, which clears the
  // random colours latched while the AHCT125 inputs floated, and caps the power.
  // v2: after the LED rail is on (board/Power).
  void Initialize();
  // Draws and sends the frame of the moment (effect, mood, test).
  void Update();

  // FastLED power cap on the 5 V rail (13 LEDs at full white draw ~0.8 A).
  void SetMaxMilliamps(uint32_t milliamps);
  void SetBrightness(uint8_t brightness);
  // Disabled = black frame, Update() draws nothing (fault, shutdown).
  void SetEnabled(bool enabled);
  bool IsEnabled() const { return enabled; }
  // Outside a test: red ring and guns glowing (Portal), or the turning
  // rainbow of SetRainbow() on every strip. Setting LedEffect.
  enum class Effect : uint8_t { RedEye = 0, Rainbow = 1, Eye = 2, Pupil = 3 };
  // Effect::Eye (B6): what the turret is doing, set by main from the state
  // machine every loop. Idle = breathing red, Acquired = steady red, Firing =
  // blinking red, Searching = cold white.
  enum class Mood : uint8_t { Idle, Acquired, Firing, Searching, Friend };
  void SetMood(Mood moodIn) { mood = moodIn; }
  // Effect::Pupil: the nine colours of the eye as control/Character draws them
  // every loop (logic/EyeLogic.h: iris, pupil, lids, in the colours of the mood).
  void SetEye(const logic::EyeRgb colours[logic::EYE_LEDS]);
  bool IsPupil() const { return effect == Effect::Pupil; }

  // LedBright, LedMaxmA, LedEffect and LedRingSwap; 10 % in reduced mode (D5).
  void ApplySettings(Settings &settings, bool reducedMode);

  // Test mode (console / web page): fixed colour on the selected strips
  // (bit 0 = ring, bit 1 = left gun, bit 2 = right gun) until ClearTest().
  void SetTestColor(uint8_t stripMask, CRGB color);
  // Same test mode, a rainbow turning around the ring (one full turn of the
  // colour wheel over the 9 LEDs), the guns following the colour of LED 1.
  void SetRainbow(uint8_t stripMask);
  void ClearTest();
  // L3 (lab aid): fixed frame with a single bit set, readable on an
  // oscilloscope: first LED of the ring = red 0x80 (bit 9 of 24, GRB order),
  // everything else 0; brightness 255 and no dithering so that the bytes
  // are sent exactly. Leaving it restores the brightness.
  void SetBitPattern(bool enabled);

  static const uint8_t RING_LEDS = 9;
  static const uint8_t GUN_LEDS = 2;

private:
  void Show();
  void DrawRainbow(uint8_t stripMask);
  void DrawEye();
  void DrawGunsGlow(uint8_t t);

  CRGB centerLeds[RING_LEDS];
  CRGB eyeColours[RING_LEDS];
  CRGB leftLeds[GUN_LEDS];
  CRGB rightLeds[GUN_LEDS];
  bool enabled = true;
  bool testMode = false;
  bool rainbow = false;
  Effect effect = Effect::RedEye;
  Mood mood = Mood::Idle;
  bool bitPattern = false;
  // Setting LedRingSwap: the upstream ring had its last LED with red and
  // green swapped; Show() swaps them back. Off for a normal ring.
  bool ringLastSwapped = true;
  uint8_t savedBrightness = 255;
  uint8_t testMask = 0;
  CRGB testColor;
};
