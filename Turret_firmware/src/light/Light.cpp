#include "Light.h"
#include "board/Power.h"
#include "logic/BoardLogic.h" // BreathLevel
#include "pins.h"

namespace {
const uint32_t DEFAULT_MAX_MILLIAMPS = 500;
const uint8_t REDUCED_BRIGHTNESS = 26;  // 10 %
const CRGB GUN_FLASH(255, 160, 60);     // the guns during a burst
const CRGB SEARCH_WHITE(110, 150, 255); // cold white-blue: "are you still there?"
} // namespace

void Light::Initialize() {
  FastLED.addLeds<WS2812, PIN_NEOPIXEL_CENTER, GRB>(centerLeds, RING_LEDS);
  FastLED.addLeds<WS2812, PIN_NEOPIXEL_LEFT, RGB>(leftLeds, GUN_LEDS);
  FastLED.addLeds<WS2812, PIN_NEOPIXEL_RIGHT, RGB>(rightLeds, GUN_LEDS);
  FastLED.setMaxPowerInVoltsAndMilliamps(5, DEFAULT_MAX_MILLIAMPS);

  FastLED.clear();
  // v2: only towards a powered ring (a patrol boot leaves the LED rail off).
  if (Power::IsOn(Rail::Led)) {
    FastLED.show();
  }
}

void Light::SetMaxMilliamps(uint32_t milliamps) {
  FastLED.setMaxPowerInVoltsAndMilliamps(5, milliamps);
}

void Light::SetBrightness(uint8_t brightness) {
  FastLED.setBrightness(brightness);
}

void Light::SetEnabled(bool enabledIn) {
  enabled = enabledIn;
  if (!enabled) {
    FastLED.clear();
    // v2: no frame towards an unpowered ring (the AHCT would feed it).
    if (Power::IsOn(Rail::Led)) {
      FastLED.show();
    }
  }
}

void Light::ApplySettings(Settings &settings, bool reducedMode) {
  SetMaxMilliamps(settings.GetInt(SettingId::LedMaxmA));
  SetBrightness(reducedMode ? REDUCED_BRIGHTNESS : settings.GetInt(SettingId::LedBright));
  int32_t value = settings.GetInt(SettingId::LedEffect);
  effect = value == 1 ? Effect::Rainbow : value == 2 ? Effect::Eye : Effect::RedEye;
  ringLastSwapped = settings.GetBool(SettingId::LedRingSwap);
}

void Light::SetTestColor(uint8_t stripMask, CRGB color) {
  testMode = true;
  rainbow = false;
  testMask = stripMask;
  testColor = color;
}

void Light::SetRainbow(uint8_t stripMask) {
  testMode = true;
  rainbow = true;
  testMask = stripMask;
}

void Light::ClearTest() {
  testMode = false;
  SetBitPattern(false);
}

void Light::SetBitPattern(bool enabled) {
  if (enabled == bitPattern) {
    return;
  }
  bitPattern = enabled;
  if (enabled) {
    savedBrightness = FastLED.getBrightness();
    FastLED.setBrightness(255); // scale8 is exact at 255 (FASTLED_SCALE8_FIXED)
    FastLED.setDither(DISABLE_DITHER);
  } else {
    FastLED.setBrightness(savedBrightness);
    FastLED.setDither(BINARY_DITHER);
  }
}

void Light::ShowExpression(uint32_t rgb, uint8_t percent, uint8_t sides) {
  expressionColor = CRGB(rgb);
  expressionColor.nscale8((uint8_t)(percent * 255U / 100U));
  expressionSides = sides;
  expressing = true;
}

void Light::Update() {
  // v2: nothing is sent while the LED rail is off (plan v2 §2.1).
  if (!enabled || !Power::IsOn(Rail::Led)) {
    return;
  }
  if (bitPattern) {
    fill_solid(centerLeds, RING_LEDS, CRGB::Black);
    fill_solid(leftLeds, GUN_LEDS, CRGB::Black);
    fill_solid(rightLeds, GUN_LEDS, CRGB::Black);
    centerLeds[0] = CRGB(0x80, 0x00, 0x00);
    FastLED.show(); // no Show(): the bytes must leave exactly as set (no ring swap)
    return;
  }
  if (testMode && rainbow) {
    DrawRainbow(testMask);
    return;
  }
  if (testMode) {
    fill_solid(centerLeds, RING_LEDS, (testMask & 1) ? testColor : CRGB::Black);
    fill_solid(leftLeds, GUN_LEDS, (testMask & 2) ? testColor : CRGB::Black);
    fill_solid(rightLeds, GUN_LEDS, (testMask & 4) ? testColor : CRGB::Black);
    Show();
    return;
  }
  if (expressing) {
    fill_solid(centerLeds, RING_LEDS, expressionColor);
    CRGB accent = expressionColor;
    accent.nscale8(128);
    fill_solid(leftLeds, GUN_LEDS, (expressionSides & 1) ? accent : CRGB::Black);
    fill_solid(rightLeds, GUN_LEDS, (expressionSides & 2) ? accent : CRGB::Black);
    Show();
    return;
  }
  if (effect == Effect::Rainbow) {
    DrawRainbow(7);
    return;
  }
  if (effect == Effect::Eye) {
    DrawEye();
    return;
  }

  DrawGunsGlow(millis() / 4);
  fill_solid(centerLeds, RING_LEDS, CRGB::Red);
  Show();
}

// Guns: the flickering fire colour of the upstream firmware.
void Light::DrawGunsGlow(uint8_t t) {
  CRGB glow = HeatColor(triwave8(t));
  fill_solid(leftLeds, GUN_LEDS, glow);
  fill_solid(rightLeds, GUN_LEDS, glow);
}

// B6: the eye follows the state machine (Mood, set by main every loop).
void Light::DrawEye() {
  uint32_t now = millis();
  DrawGunsGlow(now / 4);
  CRGB ring;
  switch (mood) {
  case Mood::Idle: {
    // Breathing red, never fully off (the eye stays visible): the raised
    // cosine of the green status LED, 4 s per breath.
    uint8_t level = logic::BreathLevel(now, 4000);
    ring = CRGB(40 + (uint16_t)level * 215 / 255, 0, 0);
    break;
  }
  case Mood::Acquired: ring = CRGB::Red; break;
  case Mood::Firing: {
    // 12 Hz blink; the guns flash bright with it.
    bool on = (now / 40) % 2 == 0;
    ring = on ? CRGB::Red : CRGB(60, 0, 0);
    if (on) {
      fill_solid(leftLeds, GUN_LEDS, GUN_FLASH);
      fill_solid(rightLeds, GUN_LEDS, GUN_FLASH);
    }
    break;
  }
  case Mood::Searching: ring = SEARCH_WHITE; break;
  case Mood::Friend: {
    // Friend mode: breathing green, the turret is harmless for a while.
    uint8_t level = logic::BreathLevel(now, 3000);
    ring = CRGB(0, 30 + (uint16_t)level * 200 / 255, 10);
    break;
  }
  }
  fill_solid(centerLeds, RING_LEDS, ring);
  Show();
}

void Light::DrawRainbow(uint8_t stripMask) {
  // One turn of the colour wheel every ~2 s (hue + 1 every 8 ms).
  uint8_t hue = millis() / 8;
  fill_solid(centerLeds, RING_LEDS, CRGB::Black);
  fill_solid(leftLeds, GUN_LEDS, CRGB::Black);
  fill_solid(rightLeds, GUN_LEDS, CRGB::Black);
  if (stripMask & 1) {
    fill_rainbow(centerLeds, RING_LEDS, hue, 256 / RING_LEDS);
  }
  if (stripMask & 2) {
    fill_solid(leftLeds, GUN_LEDS, CHSV(hue, 255, 255));
  }
  if (stripMask & 4) {
    fill_solid(rightLeds, GUN_LEDS, CHSV(hue, 255, 255));
  }
  Show();
}

// LedRingSwap: the last LED of the upstream ring has its red and green
// channels swapped (inherited correction; "led ring FF0000" shows whether
// this ring needs it).
void Light::Show() {
  CRGB &last = centerLeds[RING_LEDS - 1];
  if (ringLastSwapped) {
    std::swap(last.r, last.g);
  }
  FastLED.show();
  if (ringLastSwapped) {
    std::swap(last.r, last.g);
  }
}
