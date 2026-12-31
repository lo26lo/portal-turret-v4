#pragma once

// Pure logic of the pupil eye (LedEffect "pupil"), without Arduino: used by
// control/Character and the native tests (test/test_logic).
//
// The ring has 8 LEDs in a circle and one in the centre, last on the strip
// (the upstream ring, see LedRingSwap). A pupil is a bright lobe on the ring
// in the direction of the gaze, the centre fading as the gaze moves away from
// it; a narrow pupil is a sharp point, a wide one a broad glow. Settings
// EyeTopLed / EyeReverse say how the ring is mounted.

#include <math.h>
#include <stdint.h>
#include <stdlib.h>

namespace logic {

const uint8_t EYE_RING = 8; // LEDs around the eye
const uint8_t EYE_LEDS = 9; // the centre one is the last on the strip
const uint8_t EYE_CENTRE = 8;
const float EYE_TURN = 6.2831853f; // radians in a turn

// What the eye shows. Gaze as seen from the front of the turret: +x to the
// viewer's right (the turret's left), +y up; a length of 1 is the edge.
struct EyeLook {
  float x = 0;
  float y = 0;
  uint8_t pupil = 128; // 0 pinpoint .. 255 wide
  uint8_t lid = 0;     // 0 open .. 255 closed (blink)
  uint8_t squint = 0;  // 0 .. 255: top and bottom of the ring dimmed (suspicious, sleepy)
};

// Position of strip LED k (0..7) on the ring, in eighths of a turn clockwise
// from the top as seen from the front.
inline uint8_t EyeSlot(uint8_t k, uint8_t topLed, bool reverse) {
  int slot = reverse ? (int)topLed - (int)k : (int)k - (int)topLed;
  return (uint8_t)(((slot % EYE_RING) + EYE_RING) % EYE_RING);
}

// LED level 0..255 for a brightness 0..1 as the eye sees it: a WS2812 at 40 / 255
// already looks bright, so low levels are squeezed (gamma 2.2) and the dark
// part of the ring really goes dark behind the diffuser.
inline uint8_t EyeGamma(float brightness) {
  brightness = fminf(1.0f, fmaxf(0.0f, brightness));
  return (uint8_t)lroundf(powf(brightness, 2.2f) * 255.0f);
}

// Levels 0..255 of the nine LEDs of the strip for a look. centreMax: the
// brightest the centre LED gets, looking straight ahead (setting EyeCentre,
// 0..255: it sits right behind the diffuser and outshines the ring).
inline void RenderEye(const EyeLook &look, uint8_t topLed, bool reverse, uint8_t out[EYE_LEDS],
                      uint8_t centreMax = 64) {
  float x = look.x;
  float y = look.y;
  float m = sqrtf(x * x + y * y);
  if (m > 1.0f) {
    x /= m;
    y /= m;
    m = 1.0f;
  }
  // Half way out, the pupil is already on the ring at full brightness: with
  // eight LEDs, a pupil drawn half on the centre and half on the ring is mush.
  float edge = fminf(1.0f, m * 2.0f);
  float phi = atan2f(x, y); // from the top, clockwise
  float wide = look.pupil / 255.0f;
  float sharpness = 3.0f + (1.0f - wide) * 17.0f; // exponent of the lobe: one LED when narrow
  float iris = 0.02f + 0.06f * wide;              // a trace of the iris, almost nothing after the gamma
  float open = 1.0f - look.lid / 255.0f;
  float squint = look.squint / 255.0f;
  for (uint8_t k = 0; k < EYE_RING; k++) {
    float theta = EyeSlot(k, topLed % EYE_RING, reverse) * (EYE_TURN / EYE_RING);
    float c = cosf(theta - phi);
    float lobe = c > 0 ? powf(c, sharpness) : 0.0f;
    float level = iris + edge * lobe;
    level *= 1.0f - squint * 0.85f * fabsf(cosf(theta)); // the lids are at the top and the bottom
    out[k] = EyeGamma(level * open);
  }
  float centre = (centreMax / 255.0f) * (1.0f - edge) * (0.6f + 0.4f * wide);
  centre *= 1.0f - squint * 0.4f;
  out[EYE_CENTRE] = EyeGamma(centre * open);
}

// ---------------------------------------------------------------- colour eye
// Behind the diffuser, a single moving dot is hard to read: what shows is dark
// areas moving (a lid), and colours. The colour eye (setting EyeStyle) draws an
// iris in the colour of the mood, a pupil in another colour, and lids that
// sweep from the top down (blink) or stay half way (sleepy, suspicious, angry).

const uint32_t EYE_BLINK_MS = 220; // the lid down and up again

// Lid of a blink, 0 open .. 255 closed, `into` ms after it started.
inline uint8_t EyeBlinkLid(uint32_t into) {
  if (into >= EYE_BLINK_MS) {
    return 0;
  }
  int half = EYE_BLINK_MS / 2;
  return (uint8_t)(255 - abs((int)into - half) * 255 / half);
}

// Centre pupil (EyeStyle Horizontal): the gaze reaches the side LED (and the
// centre goes dark) at 1 / EYE_SIDE_GAIN of the way.
const float EYE_SIDE_GAIN = 1.0f / 0.6f;

struct EyeRgb {
  uint8_t r = 0;
  uint8_t g = 0;
  uint8_t b = 0;
};

inline EyeRgb EyeColour(uint8_t r, uint8_t g, uint8_t b) {
  EyeRgb c;
  c.r = r;
  c.g = g;
  c.b = b;
  return c;
}

struct EyePalette {
  EyeRgb iris;             // the ring around the pupil
  EyeRgb pupil;            // the pupil, a brighter colour
  uint8_t irisLevel = 120; // 0..255 before the gamma
  uint8_t alert = 0;       // EyeStyle Blink: 0 calm .. 255 the whole eye red at full (a target, see EyeAlert)
};

// EyeStyle Blink: the centre is always this red; a target turns the ring to it too.
const EyeRgb EYE_RED = EyeColour(255, 0, 0);
const uint32_t EYE_ALERT_RAMP_MS = 4000;

// How alarmed the eye of EyeStyle Blink looks at a target seen for seenMs,
// closeness 0 (far) .. 1 (in the zone): red at once, a quarter of the way up,
// then brighter as it stays (up to 0.775) and as it comes closer (up to full).
inline uint8_t EyeAlert(uint32_t seenMs, float closeness) {
  float t = fminf(1.0f, seenMs / (float)EYE_ALERT_RAMP_MS);
  float a = 0.25f + 0.75f * fmaxf(0.7f * t, fminf(1.0f, fmaxf(0.0f, closeness)));
  return (uint8_t)lroundf(a * 255.0f);
}

enum class EyeStyle : uint8_t {
  Pupil,      // a bright pupil on a dark ring (the first pupil eye), in the pupil colour
  Iris,       // the ring lit in the iris colour, the pupil a bright dot of the pupil colour
  DarkPupil,  // the ring lit, the pupil a dark notch in it
  Lids,       // the ring lit evenly: only the lids and the colours speak
  Horizontal, // the pupil is the centre LED; it glides to the left or the right LED of the ring,
              // a look down lowers the lid
  Blink,      // no pupil: the centre red, the ring in the mood colour, blinks only;
              // a target turns it all red, brighter and brighter (EyePalette::alert)
  Count
};

// Height of a LED on the eye: +1 at the top, -1 at the bottom, 0 the centre.
inline float EyeHeight(uint8_t k, uint8_t topLed, bool reverse) {
  if (k >= EYE_RING) {
    return 0.0f;
  }
  return cosf(EyeSlot(k, topLed % EYE_RING, reverse) * (EYE_TURN / EYE_RING));
}

// How much of a LED at height h the lids leave visible, 0..1. The upper lid
// comes down with a blink (lid) and with a squint; a strong squint also
// raises the lower lid: only the middle row stays, an angry slit.
inline float EyeLidMask(float h, uint8_t lid, uint8_t squint) {
  float l = lid / 255.0f;
  float s = squint / 255.0f;
  float upper = 1.3f - 2.6f * l - 1.3f * s;
  float lower = -1.3f + 0.9f * s * s;
  float a = fminf(1.0f, fmaxf(0.0f, (upper - h) / 0.4f + 0.5f));
  float b = fminf(1.0f, fmaxf(0.0f, (h - lower) / 0.4f + 0.5f));
  return a * b;
}

inline EyeRgb EyeMix(const EyeRgb &a, float wa, const EyeRgb &b, float wb) {
  EyeRgb c;
  c.r = (uint8_t)fminf(255.0f, a.r * wa + b.r * wb);
  c.g = (uint8_t)fminf(255.0f, a.g * wa + b.g * wb);
  c.b = (uint8_t)fminf(255.0f, a.b * wa + b.b * wb);
  return c;
}

// The nine colours of the strip (ring LEDs 0..7, then the centre) for a look.
inline void RenderEyeRgb(const EyeLook &look, EyeStyle style, const EyePalette &palette, uint8_t topLed, bool reverse,
                         uint8_t centreMax, EyeRgb out[EYE_LEDS]) {
  // Where the pupil is: the levels of the first pupil eye, without its lids.
  EyeLook open = look;
  open.lid = 0;
  open.squint = 0;
  uint8_t pupil[EYE_LEDS];
  RenderEye(open, topLed, reverse, pupil, centreMax);
  float m = sqrtf(look.x * look.x + look.y * look.y);
  float edge = fminf(1.0f, m * 2.0f);
  float iris = powf(palette.irisLevel / 255.0f, 2.2f);
  for (uint8_t k = 0; k < EYE_LEDS; k++) {
    bool centre = k == EYE_CENTRE;
    float w = pupil[k] / 255.0f; // 0..1: how much of the pupil this LED shows
    float ring = centre ? 0.5f : 1.0f;
    EyeRgb c;
    switch (style) {
    case EyeStyle::Pupil: c = EyeMix(palette.pupil, w, palette.iris, 0.0f); break;
    case EyeStyle::Iris:
      // Centre: the pupil looking straight ahead, a dim iris otherwise.
      c = EyeMix(palette.iris, iris * ring * (1.0f - w), palette.pupil, w);
      break;
    case EyeStyle::DarkPupil:
      c = centre ? EyeMix(palette.iris, iris * 0.6f * edge, palette.pupil, 0.0f)
                 : EyeMix(palette.iris, iris * (1.0f - 0.95f * fminf(1.0f, w * 1.5f)), palette.pupil, 0.0f);
      break;
    case EyeStyle::Horizontal: {
      // Crossfade while the pupil glides; from 60 % of the way, the centre is off and
      // the side LED at full: looking aside, the middle of the eye is dark.
      float p = fminf(1.0f, fmaxf(-1.0f, look.x)) * EYE_SIDE_GAIN;
      p = fminf(1.0f, fmaxf(-1.0f, p));
      uint8_t slot = centre ? 0 : EyeSlot(k, topLed % EYE_RING, reverse);
      // The centre LED sits right behind the diffuser: EyeCentre on the perceived scale, like the iris.
      float wh = centre      ? (1.0f - fabsf(p)) * powf(centreMax / 255.0f, 2.2f)
                 : slot == 2 ? fmaxf(0.0f, p)  // a quarter turn clockwise from the top: the viewer's right
                 : slot == 6 ? fmaxf(0.0f, -p) // the viewer's left
                             : 0.0f;
      c = centre ? EyeMix(palette.iris, 0.0f, palette.pupil, wh)
                 : EyeMix(palette.iris, iris * (1.0f - wh), palette.pupil, wh);
      break;
    }
    case EyeStyle::Blink: {
      // The colour turns red at once, the brightness climbs with the alert (on the perceived scale).
      float a = palette.alert / 255.0f;
      float red = fminf(1.0f, a * 4.0f);
      float calm = centre ? centreMax / 255.0f : palette.irisLevel / 255.0f;
      float level = powf(calm + (1.0f - calm) * a, 2.2f);
      c = centre ? EyeMix(EYE_RED, level, EYE_RED, 0.0f)
                 : EyeMix(palette.iris, level * (1.0f - red), EYE_RED, level * red);
      break;
    }
    case EyeStyle::Lids:
    case EyeStyle::Count: c = EyeMix(palette.iris, iris * ring, palette.pupil, 0.0f); break;
    }
    // Horizontal: a look down lowers the upper lid (as a real eye does), up to 45 %.
    uint8_t lid = look.lid;
    if (style == EyeStyle::Horizontal && look.y < 0) {
      lid = (uint8_t)fmaxf(lid, fminf(1.0f, -look.y) * 0.45f * 255.0f);
    }
    float visible = EyeLidMask(EyeHeight(k, topLed, reverse), lid, look.squint);
    out[k] = EyeMix(c, visible, c, 0.0f);
  }
  if (centreMax == 0) {
    out[EYE_CENTRE] = EyeRgb(); // EyeCentre 0: the centre LED stays off whatever the style
  }
}

// Where the eye wants to look; EyeAnimator moves there like an eye (quick
// saccades, small tremor, blinks).
struct EyeGoal {
  bool fixed = false; // look at (x, y); otherwise wander around it
  float x = 0;
  float y = 0;
  float wander = 0.6f; // wandering: how far from (x, y), 0..1
  uint8_t pupil = 128;
  uint8_t squint = 0;
  bool blinks = true;         // no blink during a burst
  uint16_t blinkGapMs = 4500; // mean time between blinks
  bool frantic = false;       // picked up: quick saccades everywhere, quick blinks
  bool horizontal = false;    // EyeStyle Horizontal: wander left / centre / right, now and then down
  uint16_t glideMs = 60;      // a saccade takes this long (most of the way)
};

class EyeAnimator {
public:
  // Called every loop with a fresh random number (esp_random() in the firmware).
  EyeLook Update(uint32_t now, const EyeGoal &goal, uint32_t rnd) {
    uint32_t dt = started ? now - lastAt : 0;
    if (dt > 200) {
      dt = 200;
    }
    started = true;
    lastAt = now;
    // Next fixation point: the goal, or a random point around it when wandering.
    if (goal.fixed && !goal.frantic) {
      aimX = goal.x;
      aimY = goal.y;
    } else if ((int32_t)(now - nextSaccadeAt) >= 0) {
      // A calm eye: it rests 2 to 5.5 s on a point out on the ring, then looks a
      // little aside (up to a LED and a half), and only now and then across.
      float span = goal.frantic ? 1.0f : goal.wander;
      float reach = span * (0.75f + 0.25f * Unit(rnd >> 11));
      if (goal.horizontal) {
        // Straight ahead half of the time, else to one side; one time in eight, down.
        uint32_t pick = (rnd >> 28) & 7;
        float side = goal.frantic ? (Unit(rnd) < 0.5f ? -1.0f : 1.0f) : (pick < 4 ? 0.0f : pick & 1 ? 1.0f : -1.0f);
        aimX = goal.x + side; // a look aside goes all the way: the centre goes dark
        aimY = goal.y + (pick == 7 && !goal.frantic ? -0.7f : 0.0f);
      } else {
        float angle = atan2f(aimX - goal.x, aimY - goal.y);
        bool across = goal.frantic || (rnd >> 29) == 0; // 1 in 8
        angle += across ? (Unit(rnd) - 0.5f) * 6.2831853f : (Unit(rnd) - 0.5f) * 2.4f;
        aimX = goal.x + reach * sinf(angle);
        aimY = goal.y + reach * cosf(angle);
      }
      uint32_t gap = goal.frantic ? 120 + (rnd >> 22) % 250 : 2000 + (rnd >> 20) % 3500;
      nextSaccadeAt = now + gap;
    }
    // Saccade: most of the way in glideMs, then still.
    float step = fminf(1.0f, (float)dt / (goal.glideMs > 0 ? goal.glideMs : 1));
    x += (aimX - x) * step;
    y += (aimY - y) * step;
    // Tremor every 250 ms or so, a hundredth of the travel.
    if ((rnd & 0x3F) == 0) {
      x += (Unit(rnd >> 7) - 0.5f) * 0.04f;
      y += (Unit(rnd >> 17) - 0.5f) * 0.04f;
    }
    // Pupil and squint ease in over ~300 ms.
    float ease = fminf(1.0f, dt / 300.0f);
    pupil += (goal.pupil - pupil) * ease;
    squint += (goal.squint - squint) * ease;
    // Blinks: the lid sweeps down and up again in EYE_BLINK_MS.
    if (blinkAt == 0) {
      blinkAt = now + 1000 + rnd % goal.blinkGapMs;
    }
    uint8_t lid = 0;
    if (goal.blinks || goal.frantic) {
      int32_t into = (int32_t)(now - blinkAt);
      if (into >= (int32_t)EYE_BLINK_MS) {
        uint32_t gap = goal.frantic ? 400 : goal.blinkGapMs;
        // One time in three, a second blink right after the first.
        bool twice = !secondBlink && (rnd >> 24) % 3 == 0;
        secondBlink = twice;
        blinkAt = twice ? now + 90 : now + gap / 2 + rnd % (gap + 1);
      } else if (into >= 0) {
        lid = EyeBlinkLid((uint32_t)into);
      }
    }
    EyeLook look;
    look.x = x;
    look.y = y;
    look.pupil = (uint8_t)lroundf(pupil);
    look.squint = (uint8_t)lroundf(squint);
    look.lid = lid;
    return look;
  }

private:
  static float Unit(uint32_t r) { return (r & 0x3FF) / 1023.0f; }

  bool started = false;
  uint32_t lastAt = 0;
  uint32_t nextSaccadeAt = 0;
  uint32_t blinkAt = 0;
  bool secondBlink = false; // the blink under way is the second of a pair
  float aimX = 0;
  float aimY = 0;
  float x = 0;
  float y = 0;
  float pupil = 128;
  float squint = 0;
};

} // namespace logic
