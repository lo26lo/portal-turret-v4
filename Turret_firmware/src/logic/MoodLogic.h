#pragma once

// Pure logic of the turret's mood (setting MoodProfile), without Arduino: used
// by control/Character and the native tests (test/test_logic).
//
// Four gauges, 0..100, drift back to the resting levels of the profile and move
// with what happens (a target, a cycle, being picked up). The mood decides how
// the turret meets a target in its zone (fire at once, hesitate, sulk...) and
// which gesture it makes while waiting. Random numbers come from the caller.

#include <stdint.h>

namespace logic {

enum class MoodProfile : uint8_t { Off, Normal, Grumpy, Curious, Sleepy, Diva, Nervous, Count };

struct MoodTraits {
  const char *name;
  uint8_t energy; // resting levels of the four gauges
  uint8_t annoyance;
  uint8_t curiosity;
  uint8_t trust;
  uint8_t temper;   // annoyance added by an irritation
  uint8_t doubt;    // % chance to hesitate on a target, before the mood
  uint8_t restless; // gestures while waiting: 0 never .. 10 often
  uint8_t chatter;  // 0..100: likes to show off (pride after a cycle from 60)
  uint8_t drain;    // energy spent by a firing cycle
};

// Same order as MoodProfile and as the options of the setting.
const MoodTraits MOOD_TRAITS[(int)MoodProfile::Count] = {
    {"off", 70, 20, 40, 60, 0, 0, 0, 0, 0},         {"normal", 70, 20, 45, 60, 6, 15, 3, 40, 8},
    {"grumpy", 60, 45, 25, 35, 14, 10, 2, 50, 6},   {"curious", 75, 15, 75, 60, 4, 25, 7, 40, 8},
    {"sleepy", 30, 20, 25, 70, 4, 30, 2, 20, 14},   {"diva", 80, 25, 50, 55, 8, 20, 5, 80, 8},
    {"nervous", 75, 35, 60, 25, 10, 35, 6, 50, 10},
};

inline const MoodTraits &TraitsOf(uint8_t profile) {
  return MOOD_TRAITS[profile < (int)MoodProfile::Count ? profile : (int)MoodProfile::Normal];
}

struct Mood {
  int16_t energy = 70;
  int16_t annoyance = 20;
  int16_t curiosity = 45;
  int16_t trust = 60;
};

// What the mood looks like: the colour of the ring (EyeStyle Blink) and the
// face of the mood page on the OLED. The first that applies wins.
enum class MoodFace : uint8_t { Calm, Angry, Sleepy, Curious, Nervous, Friend, Count };

inline MoodFace FaceOf(const Mood &mood, bool friendMode) {
  if (friendMode) {
    return MoodFace::Friend;
  }
  if (mood.annoyance >= 60) {
    return MoodFace::Angry;
  }
  if (mood.energy < 30) {
    return MoodFace::Sleepy;
  }
  if (mood.curiosity >= 65) {
    return MoodFace::Curious;
  }
  if (mood.trust < 25) {
    return MoodFace::Nervous;
  }
  return MoodFace::Calm;
}

inline const char *FaceName(MoodFace face, bool french) {
  switch (face) {
  case MoodFace::Angry: return french ? "fâchée" : "angry";
  case MoodFace::Sleepy: return french ? "endormie" : "sleepy";
  case MoodFace::Curious: return french ? "curieuse" : "curious";
  case MoodFace::Nervous: return french ? "nerveuse" : "nervous";
  case MoodFace::Friend: return french ? "amicale" : "friendly";
  case MoodFace::Calm:
  case MoodFace::Count: break;
  }
  return french ? "calme" : "calm";
}

inline int16_t MoodClamp(int value) {
  return (int16_t)(value < 0 ? 0 : value > 100 ? 100 : value);
}

inline void MoodReset(Mood &m, const MoodTraits &t) {
  m.energy = t.energy;
  m.annoyance = t.annoyance;
  m.curiosity = t.curiosity;
  m.trust = t.trust;
}

// One step of `step` towards `rest`.
inline int16_t MoodDrift(int16_t value, int rest, int step) {
  if (value < rest) {
    return MoodClamp(value + step > rest ? rest : value + step);
  }
  if (value > rest) {
    return MoodClamp(value - step < rest ? rest : value - step);
  }
  return value;
}

const uint32_t MOOD_TICK_MS = 5000;

// Every MOOD_TICK_MS. resting: Idle with nothing around: energy comes back
// (above its resting level too) and boredom makes the turret curious.
inline void MoodTick(Mood &m, const MoodTraits &t, bool resting) {
  m.energy = resting ? MoodClamp(m.energy + 1) : MoodDrift(m.energy, t.energy, 1);
  m.annoyance = MoodDrift(m.annoyance, t.annoyance, 2);
  m.curiosity =
      resting && m.curiosity < t.curiosity + 25 ? MoodClamp(m.curiosity + 1) : MoodDrift(m.curiosity, t.curiosity, 1);
  m.trust = MoodDrift(m.trust, t.trust, 1);
}

enum class MoodEvent : uint8_t {
  TargetAppeared, // a new target on the radar
  TargetLingers,  // a target stays near the zone (every few seconds while it does)
  Cycle,          // a firing cycle started
  Hesitated,      // decided not to fire
  Gesture,        // made a moving gesture
  PickedUp,       // lifted or tipped (IMU)
  Friend,         // greeted a friend
};

inline void MoodApply(Mood &m, const MoodTraits &t, MoodEvent event) {
  switch (event) {
  case MoodEvent::TargetAppeared:
    m.curiosity = MoodClamp(m.curiosity + 8);
    m.energy = MoodClamp(m.energy + 2);
    break;
  case MoodEvent::TargetLingers: m.annoyance = MoodClamp(m.annoyance + t.temper / 2 + 1); break;
  case MoodEvent::Cycle:
    m.energy = MoodClamp(m.energy - t.drain);
    m.annoyance = MoodClamp(m.annoyance - 20);
    m.curiosity = MoodClamp(m.curiosity - 5);
    break;
  case MoodEvent::Hesitated:
    m.annoyance = MoodClamp(m.annoyance + 10 + t.temper);
    m.trust = MoodClamp(m.trust - 3);
    break;
  case MoodEvent::Gesture: m.energy = MoodClamp(m.energy - 2); break;
  case MoodEvent::PickedUp:
    m.trust = MoodClamp(m.trust - 30);
    m.annoyance = MoodClamp(m.annoyance + 15);
    m.energy = MoodClamp(m.energy + 10);
    break;
  case MoodEvent::Friend:
    m.trust = MoodClamp(m.trust + 12);
    m.annoyance = MoodClamp(m.annoyance - 10);
    break;
  }
}

// How the turret meets a target in its zone.
enum class Reaction : uint8_t {
  Fire,             // the usual cycle, at once
  Hesitate,         // opens, closes, half opens... and decides not to
  HesitateThenFire, // the same, then fires after all
  Suspicious,       // half open, watches, closes: fires next time (annoyance)
  Sulk,             // turns its head away and refuses
};

struct TargetFacts {
  bool fast = false;        // FastCms: no time for moods
  bool moves = true;        // MoodMoves and the gesture budget allow a moving gesture
  uint8_t recentCycles = 0; // in the last ten minutes
  int32_t maxCycles = 0;    // MaxCycles10Min, 0 = no limit
};

// roll: 0..99, a fresh random number.
inline Reaction ReactToTarget(const Mood &m, const MoodTraits &t, const TargetFacts &f, uint8_t roll) {
  if (f.fast || !f.moves || t.doubt == 0 || m.annoyance >= 75) {
    return Reaction::Fire; // angry turrets have no second thoughts
  }
  bool nearLimit = f.maxCycles > 0 && f.recentCycles + 1 >= f.maxCycles;
  if ((nearLimit || m.trust < 20) && t.temper >= 10 && roll < 40) {
    return Reaction::Sulk;
  }
  int doubt = t.doubt + (m.trust < 40 ? 10 : 0) + (m.energy < 25 ? 15 : 0) - m.annoyance / 3;
  if (roll < doubt) {
    return m.annoyance >= 40 ? Reaction::HesitateThenFire : Reaction::Hesitate;
  }
  if (roll < doubt + m.curiosity / 5) {
    return Reaction::Suspicious;
  }
  return Reaction::Fire;
}

// Gestures while waiting in Idle.
enum class IdleMove : uint8_t { None, Glance, Peek, Stretch, Nap, Impatience, FakeAlarm, Pride };

struct IdleFacts {
  bool targetOutside = false;  // a live target outside the zone
  bool targetLingers = false;  // ... staying near the zone for a while
  bool targetVanished = false; // a target came and went within a second or so
  bool justCycled = false;     // a cycle ended a few seconds ago
  uint32_t quietMs = 0;        // nothing on the radar for this long
  uint32_t sinceGestureMs = 0; // since the last gesture
  bool moves = true;           // a moving gesture is allowed (MoodMoves, budget, upright)
};

// At most one gesture every 60 s / restless (normal: 20 s).
inline IdleMove PickIdleMove(const Mood &m, const MoodTraits &t, const IdleFacts &f, uint8_t roll) {
  if (t.restless == 0 || f.sinceGestureMs < 60000u / t.restless) {
    return IdleMove::None;
  }
  if (f.justCycled && t.chatter >= 60 && f.moves) {
    return IdleMove::Pride;
  }
  if (f.targetVanished && m.trust < 50 && f.moves) {
    return IdleMove::FakeAlarm;
  }
  if (f.targetLingers && m.annoyance > 40 && f.moves) {
    return IdleMove::Impatience;
  }
  if (f.targetOutside && roll < m.curiosity && f.moves) {
    return m.curiosity > 70 && (roll & 1) ? IdleMove::Peek : IdleMove::Glance;
  }
  if (m.energy < 25 && f.quietMs > 30000) {
    return IdleMove::Nap; // the eye only
  }
  if (f.sinceGestureMs > 600000u && roll < 20 && f.moves) {
    return IdleMove::Stretch;
  }
  return IdleMove::None;
}

} // namespace logic
