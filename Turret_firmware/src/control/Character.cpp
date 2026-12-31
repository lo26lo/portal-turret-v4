#include "Character.h"

#include <esp_system.h>
#include <math.h>

#include "Turret.h"
#include "board/Log.h"
#include "logic/CycleLogic.h"
#include "states/FiringState.h"

static_assert((int)Voice::Activate == logic::VoiceActivate && (int)Voice::Shutdown == logic::VoiceShutdown &&
                  (int)Voice::Retire == logic::VoiceRetire && (int)Voice::Search == logic::VoiceSearch &&
                  (int)Voice::Alarm == logic::VoiceAlarm,
              "logic::GestureVoice must follow Voice");

namespace {
const uint32_t HOUR_MS = 3600UL * 1000UL;
const uint32_t LOOK_COMMAND_MS = 20000;
const uint32_t PANIC_MS = 3000;
const uint32_t LINGER_MS = 4000;      // near the zone this long = lingering
const uint32_t VANISH_MS = 1500;      // came and went within this = "something moved"
const uint32_t JUST_CYCLED_MS = 8000; // pride window after a cycle
const float GAZE_SPAN_DEG = 40.0f;    // a target this far aside = the edge of the eye

float Clamp1(float v) {
  return v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v;
}

const char *IdleGestureName(logic::IdleMove move) {
  switch (move) {
  case logic::IdleMove::Glance: return "glance";
  case logic::IdleMove::Peek: return "peek";
  case logic::IdleMove::Stretch: return "stretch";
  case logic::IdleMove::Nap: return "nap";
  case logic::IdleMove::Impatience: return "impatience";
  case logic::IdleMove::FakeAlarm: return "fake-alarm";
  case logic::IdleMove::Pride: return "pride";
  case logic::IdleMove::None: break;
  }
  return nullptr;
}
} // namespace

void Character::Initialize(Turret &turretIn) {
  turret = &turretIn;
  uint32_t now = millis();
  profile = (uint8_t)turret->settings.GetInt(SettingId::MoodProfile);
  logic::MoodReset(mood, logic::TraitsOf(profile));
  tickAt = now;
  lastGestureAt = now; // no gesture right after the boot
  reactAgainAt = now;
  quietSince = now;
}

uint8_t Character::Roll() const {
  return (uint8_t)(esp_random() % 100);
}

void Character::ResetMood() {
  logic::MoodReset(mood, logic::TraitsOf(profile));
}

bool Character::NearestTarget(int16_t &x, int16_t &y) const {
  bool found = false;
  long best = 0;
  for (uint8_t i = 0; i < TRACK_COUNT; i++) {
    const RadarTarget &t = turret->radar.GetTarget(i);
    if (!t.available) {
      continue;
    }
    long d = (long)t.x * t.x + (long)t.y * t.y;
    if (!found || d < best) {
      found = true;
      best = d;
      x = t.x;
      y = t.y;
    }
  }
  return found;
}

bool Character::TargetAngle(float &deg) const {
  int16_t x, y;
  if (!NearestTarget(x, y) || y <= 0) {
    return false;
  }
  deg = atan2f((float)x, (float)y) * 57.29578f;
  return true;
}

uint8_t Character::MovesLastHour(uint32_t now) const {
  uint8_t count = 0;
  for (uint8_t i = 0; i < moveCount; i++) {
    if (now - moveTimes[i] < HOUR_MS) {
      count++;
    }
  }
  return count;
}

bool Character::MovesAllowed(uint32_t now) const {
  Settings &settings = turret->settings;
  return settings.GetBool(SettingId::MoodMoves) && !asleep && turret->motion.CanDeploy() &&
         MovesLastHour(now) < settings.GetInt(SettingId::MoodMaxHour);
}

// ------------------------------------------------------------------ decisions

const logic::Gesture *Character::ReactToTarget(uint32_t now, int16_t speedCms) {
  if (profile == (uint8_t)logic::MoodProfile::Off) {
    return nullptr;
  }
  Settings &settings = turret->settings;
  logic::TargetFacts facts;
  facts.fast = logic::IsFastTarget(speedCms, settings.GetInt(SettingId::FastCms));
  facts.moves = MovesAllowed(now);
  facts.recentCycles = (uint8_t)min<uint32_t>(255, turret->stats.CyclesInLast(600000, now));
  facts.maxCycles = settings.GetInt(SettingId::MaxCycles10Min);
  switch (logic::ReactToTarget(mood, logic::TraitsOf(profile), facts, Roll())) {
  case logic::Reaction::Fire: return nullptr;
  case logic::Reaction::Hesitate: return logic::FindGesture("hesitate");
  case logic::Reaction::HesitateThenFire: return logic::FindGesture("hesitate-fire");
  case logic::Reaction::Suspicious: return logic::FindGesture("suspicious");
  case logic::Reaction::Sulk: return logic::FindGesture("sulk");
  }
  return nullptr;
}

const logic::Gesture *Character::IdleGesture(uint32_t now) {
  if (profile == (uint8_t)logic::MoodProfile::Off || asleep) {
    return nullptr;
  }
  logic::IdleFacts facts;
  int16_t x, y;
  facts.targetOutside = NearestTarget(x, y) && turret->radar.FirstTargetInZone() < 0;
  facts.targetLingers = lingering;
  facts.targetVanished = vanished && now - vanishedAt < 3000;
  facts.justCycled = justCycled && now - justCycledAt < JUST_CYCLED_MS;
  facts.quietMs = now - quietSince;
  facts.sinceGestureMs = now - lastGestureAt;
  facts.moves = MovesAllowed(now);
  const char *name = IdleGestureName(logic::PickIdleMove(mood, logic::TraitsOf(profile), facts, Roll()));
  if (name == nullptr) {
    return nullptr;
  }
  justCycled = false;
  vanished = false;
  return logic::FindGesture(name);
}

const logic::Gesture *Character::FriendGesture(uint32_t now) {
  logic::MoodApply(mood, logic::TraitsOf(profile), logic::MoodEvent::Friend);
  if (profile == (uint8_t)logic::MoodProfile::Off || !MovesAllowed(now)) {
    return nullptr;
  }
  return logic::FindGesture("bow");
}

void Character::GestureStarted(const logic::Gesture &g, uint32_t now) {
  gesture = &g;
  lastGestureAt = now;
  gestureGaze = Gaze::Own;
  gesturePupil = 128;
  gestureSquint = 0;
  if (logic::GestureMoves(g)) {
    moveTimes[moveHead] = now;
    moveHead = (moveHead + 1) % MOVE_LOG;
    if (moveCount < MOVE_LOG) {
      moveCount++;
    }
    logic::MoodApply(mood, logic::TraitsOf(profile), logic::MoodEvent::Gesture);
  }
  Log.printf("Mood %s: %s (energy %d, annoyance %d, curiosity %d, trust %d)\n", ProfileName(), g.name, mood.energy,
             mood.annoyance, mood.curiosity, mood.trust);
}

void Character::GestureEnded(const logic::Gesture &g, logic::GestureOutcome outcome, uint32_t now) {
  gesture = nullptr;
  gestureGaze = Gaze::Own;
  gestureSquint = 0;
  headDeg = 0;
  lastGestureAt = now;
  bool reaction = strcmp(g.name, "hesitate") == 0 || strcmp(g.name, "suspicious") == 0 || strcmp(g.name, "sulk") == 0;
  if (reaction && outcome == logic::GestureOutcome::Done) {
    // It decided not to fire: more annoyed, and a few seconds before it reconsiders.
    logic::MoodApply(mood, logic::TraitsOf(profile), logic::MoodEvent::Hesitated);
    reactAgainAt = now + 4000 + esp_random() % 6000;
  }
}

void Character::GestureGaze(Gaze mode, float x, float y, uint8_t pupil) {
  gestureGaze = mode;
  gazeX = x;
  gazeY = y;
  gesturePupil = pupil;
}

void Character::EyeLookAt(float x, float y, uint32_t now) {
  eyeCommand = EyeCommand::Look;
  commandX = Clamp1(x);
  commandY = Clamp1(y);
  commandUntil = now + LOOK_COMMAND_MS;
}

void Character::EyeLed(int8_t led, uint32_t now) {
  eyeCommand = EyeCommand::Led;
  commandLed = led;
  commandUntil = now + LOOK_COMMAND_MS;
}

// ------------------------------------------------------------------ every loop

// What happened since the last loop: targets, cycles, being picked up.
void Character::Track(uint32_t now, StateId state) {
  const logic::MoodTraits &traits = logic::TraitsOf(profile);
  Radar &radar = turret->radar;
  uint8_t count = 0;
  bool nearZone = false;
  int32_t reach = turret->settings.GetInt(SettingId::DetectMaxMm) * 13 / 10;
  for (uint8_t i = 0; i < TRACK_COUNT; i++) {
    const RadarTarget &t = radar.GetTarget(i);
    if (!t.available) {
      continue;
    }
    count++;
    if (!radar.IsInZone(t) && (long)t.x * t.x + (long)t.y * t.y < (long)reach * reach) {
      nearZone = true;
    }
  }
  if (count > 0 && lastCount == 0) {
    appearedAt = now;
    logic::MoodApply(mood, traits, logic::MoodEvent::TargetAppeared);
  }
  if (count == 0 && lastCount > 0 && now - appearedAt < VANISH_MS) {
    vanished = true;
    vanishedAt = now;
  }
  if (count > 0) {
    quietSince = now;
  }
  lastCount = count;
  // A target that hangs about near the zone without entering it annoys.
  if (!nearZone) {
    lingerSince = now;
    lingering = false;
  } else if (now - lingerSince >= LINGER_MS) {
    lingering = true;
    if (now - lingerTickAt >= LINGER_MS) {
      lingerTickAt = now;
      logic::MoodApply(mood, traits, logic::MoodEvent::TargetLingers);
    }
  }
  // A cycle: started (Activate), and just over (back in Idle).
  if (state == StateId::Activate && lastState != StateId::Activate) {
    logic::MoodApply(mood, traits, logic::MoodEvent::Cycle);
  }
  if (state == StateId::Idle && lastState == StateId::Disengage) {
    justCycled = true;
    justCycledAt = now;
  }
  lastState = state;
  // Picked up or tipped (IMU): panic in the eye.
  Motion &motion = turret->motion;
  bool upright = !motion.CanCheckUpright() || motion.IsUpright();
  if (!upright && wasUpright) {
    logic::MoodApply(mood, traits, logic::MoodEvent::PickedUp);
    panicUntil = now + PANIC_MS;
  }
  wasUpright = upright;
}

logic::EyeGoal Character::Goal(uint32_t now, StateId state) const {
  logic::EyeGoal goal;
  int16_t tx, ty;
  bool target = NearestTarget(tx, ty);
  float flip = turret->settings.GetBool(SettingId::EyeFlipX) ? -1.0f : 1.0f;
  // Where the target is for the eye: its angle less the head's own turn.
  float head =
      state == StateId::Gesture ? headDeg
      : (turret->settings.GetBool(SettingId::AimZ) && (state == StateId::FiringState || state == StateId::Searching))
          ? FiringState::LastAimDeg()
          : 0.0f;
  float targetX = 0, targetY = 0;
  if (target && ty > 0) {
    float angle = atan2f((float)tx, (float)ty) * 57.29578f;
    targetX = Clamp1((angle - head) / GAZE_SPAN_DEG) * flip;
    float distance = sqrtf((float)tx * tx + (float)ty * ty);
    targetY = Clamp1((1200.0f - distance) / 4000.0f); // a close target: the eye looks a little down
    targetY = targetY > 0 ? -targetY : 0;
  }
  if ((int32_t)(now - panicUntil) < 0) {
    goal.frantic = true;
    goal.pupil = 20;
    return goal;
  }
  int energy = mood.energy;
  switch (state) {
  case StateId::Activate:
  case StateId::FiringState:
    goal.fixed = target;
    goal.x = targetX;
    goal.y = targetY;
    goal.wander = 0.2f;
    goal.pupil = 15;
    goal.squint = (uint8_t)min(200, mood.annoyance * 2);
    goal.blinks = state == StateId::Activate;
    return goal;
  case StateId::Searching:
    goal.fixed = target;
    goal.x = targetX;
    goal.y = targetY;
    goal.wander = 0.95f;
    goal.pupil = 50;
    return goal;
  case StateId::Gesture:
    goal.pupil = gesturePupil;
    goal.squint = gestureSquint;
    switch (gestureGaze) {
    case Gaze::Fixed:
      goal.fixed = true;
      goal.x = gazeX;
      goal.y = gazeY;
      return goal;
    case Gaze::Target:
      goal.fixed = true;
      goal.x = targetX;
      goal.y = targetY;
      return goal;
    case Gaze::Away:
      goal.fixed = true;
      goal.x = target ? -targetX : 0.8f;
      goal.y = -0.2f;
      return goal;
    case Gaze::Own: break;
    }
    goal.wander = 0.5f;
    return goal;
  default: break;
  }
  // Idle, Manual...: the eye of the mood. A target catches its eye (more so when curious).
  if (target && (mood.curiosity > 15 || turret->radar.FirstTargetInZone() >= 0)) {
    goal.fixed = true;
    goal.x = targetX;
    goal.y = targetY;
    goal.pupil = (uint8_t)max(20, 150 - mood.curiosity);
  } else {
    goal.wander = 0.25f + energy / 200.0f;
    goal.pupil = (uint8_t)min(255, 110 + (100 - energy));
  }
  if (energy < 30) {
    goal.squint = (uint8_t)((30 - energy) * 6); // drowsy
    goal.blinkGapMs = 2500;
  }
  if (turret->board.IsFriend()) {
    goal.pupil = 230;
  }
  return goal;
}

void Character::Update(uint32_t now, StateId state, bool asleepIn) {
  asleep = asleepIn;
  uint8_t wanted = (uint8_t)turret->settings.GetInt(SettingId::MoodProfile);
  if (wanted != profile) {
    profile = wanted;
    ResetMood();
    Log.printf("Mood: profile %s\n", ProfileName());
  }
  Track(now, state);
  while (now - tickAt >= logic::MOOD_TICK_MS) {
    tickAt += logic::MOOD_TICK_MS;
    bool resting = state == StateId::Idle && lastCount == 0;
    logic::MoodTick(mood, logic::TraitsOf(profile), resting);
  }

  // The eye.
  if (eyeCommand != EyeCommand::None && (int32_t)(now - commandUntil) >= 0) {
    eyeCommand = EyeCommand::None;
  }
  logic::EyeGoal goal = Goal(now, state);
  if (eyeCommand == EyeCommand::Look) {
    goal = logic::EyeGoal();
    goal.fixed = true;
    goal.x = commandX;
    goal.y = commandY;
    goal.pupil = 40;
  }
  Settings &settings = turret->settings;
  logic::EyeStyle style =
      (logic::EyeStyle)constrain(settings.GetInt(SettingId::EyeStyle), 0, (int)logic::EyeStyle::Count - 1);
  bool horizontal = style == logic::EyeStyle::Horizontal;
  goal.horizontal = horizontal;
  goal.glideMs = horizontal && !goal.frantic ? 200 : 60; // the centre pupil glides to the side
  look = animator.Update(now, goal, esp_random());
  int32_t sinceBlink = (int32_t)(now - blinkAt);
  if (sinceBlink >= 0 && sinceBlink < (int32_t)logic::EYE_BLINK_MS) { // a blink asked by a gesture
    look.lid = logic::EyeBlinkLid((uint32_t)sinceBlink);
  }
  if (lidCommand > 0 && (int32_t)(now - lidUntil) >= 0) {
    lidCommand = 0;
  }
  uint8_t held = (uint8_t)(lidCommand * 255 / 100); // "eye lid": blinks still close it all the way
  look.lid = max(look.lid, held);
  int16_t tx, ty;
  if (state == StateId::Searching && !NearestTarget(tx, ty) && eyeCommand == EyeCommand::None) {
    // Searching with nobody in sight: the pupil runs round the ring, a turn every 0.9 s
    // (centre pupil: it sweeps left and right, a round trip every 1.6 s).
    float angle = (now % (horizontal ? 1600 : 900)) / (horizontal ? 1600.0f : 900.0f) * 6.2831853f;
    look.x = (horizontal ? 1.0f : 0.9f) * sinf(angle);
    look.y = horizontal ? 0.0f : 0.9f * cosf(angle);
    look.pupil = 30;
  }
  logic::EyePalette palette = Palette(now, state);
  if (style == logic::EyeStyle::Blink) {
    // The red alert fades in and out over a quarter of a second.
    float dt = min<uint32_t>(200, now - alertAt);
    alertAt = now;
    alert += (AlertGoal(now, state) - alert) * fminf(1.0f, dt / 250.0f);
    palette = BlinkPalette(now, state);
    palette.alert = (uint8_t)lroundf(alert * 255.0f);
    if (state == StateId::FiringState) {
      palette.alert = (now / 40) % 2 ? 255 : 150; // a burst: it flickers at 12 Hz with the guns
    }
    if (state == StateId::Activate || state == StateId::FiringState) {
      look.squint = 0; // all red, no slit
    }
  }
  logic::RenderEyeRgb(look, style, palette, (uint8_t)settings.GetInt(SettingId::EyeTopLed),
                      settings.GetBool(SettingId::EyeReverse),
                      (uint8_t)(settings.GetInt(SettingId::EyeCentre) * 255 / 100), colours);
  for (uint8_t i = 0; i < logic::EYE_LEDS; i++) {
    if (eyeCommand == EyeCommand::Led) {
      colours[i] = i == commandLed ? logic::EyeColour(255, 255, 255) : logic::EyeColour(0, 0, 0);
    } else if (asleep) {
      colours[i] = logic::EyeMix(colours[i], 1.0f / 6.0f, colours[i], 0.0f);
    }
    levels[i] = max(colours[i].r, max(colours[i].g, colours[i].b));
  }
  turret->light.SetEye(colours);
}

// The colours of the eye: the state first (searching, friend, firing), then the mood.
logic::EyePalette Character::Palette(uint32_t now, StateId state) const {
  logic::EyePalette p;
  if (state == StateId::Searching) {
    p.iris = logic::EyeColour(60, 90, 255); // cold white-blue: "are you still there?"
    p.pupil = logic::EyeColour(230, 240, 255);
    p.irisLevel = 110;
    return p;
  }
  if (state == StateId::Activate || state == StateId::FiringState) {
    p.iris = logic::EyeColour(255, 0, 0);
    p.pupil = logic::EyeColour(255, 200, 120);
    // A burst: the iris blinks at 12 Hz with the guns.
    p.irisLevel = state == StateId::FiringState ? ((now / 40) % 2 ? 255 : 70) : 170;
    return p;
  }
  if (turret->board.IsFriend()) {
    p.iris = logic::EyeColour(0, 180, 30);
    p.pupil = logic::EyeColour(200, 255, 200);
    p.irisLevel = 120;
    return p;
  }
  if (mood.annoyance >= 60) { // angry: vivid red, the iris throbs
    p.iris = logic::EyeColour(255, 0, 0);
    p.pupil = logic::EyeColour(255, 150, 40);
    float throb = 0.6f + 0.4f * sinf((now % 700) / 700.0f * 6.2831853f);
    p.irisLevel = (uint8_t)(160 * throb);
  } else if (mood.energy < 30) { // sleepy: purple
    p.iris = logic::EyeColour(90, 0, 170);
    p.pupil = logic::EyeColour(255, 120, 220);
    p.irisLevel = 90;
  } else if (mood.curiosity >= 65) { // curious: amber
    p.iris = logic::EyeColour(255, 90, 0);
    p.pupil = logic::EyeColour(255, 230, 170);
    p.irisLevel = 120;
  } else if (mood.trust < 25) { // nervous: orange, a yellow pupil
    p.iris = logic::EyeColour(255, 40, 0);
    p.pupil = logic::EyeColour(255, 255, 120);
    p.irisLevel = 120;
  } else { // the Portal eye: red, an orange-white pupil
    p.iris = logic::EyeColour(200, 0, 0);
    p.pupil = logic::EyeColour(255, 150, 60);
    p.irisLevel = 120;
  }
  return p;
}

logic::MoodFace Character::Face() const {
  return logic::FaceOf(mood, turret != nullptr && turret->board.IsFriend());
}

// EyeStyle Blink: the ring in the colour of the mood (the centre stays red), white when all is well.
logic::EyePalette Character::BlinkPalette(uint32_t now, StateId state) const {
  logic::EyePalette p;
  p.irisLevel = 120;
  p.pupil = logic::EYE_RED;
  if (state == StateId::Searching) {
    p.iris = logic::EyeColour(60, 90, 255); // cold blue: "are you still there?"
    return p;
  }
  switch (Face()) {
  case logic::MoodFace::Friend: p.iris = logic::EyeColour(0, 200, 40); break;
  case logic::MoodFace::Angry: // orange, throbbing (red is for targets)
    p.iris = logic::EyeColour(255, 70, 0);
    p.irisLevel = (uint8_t)(120 * (0.7f + 0.3f * sinf((now % 700) / 700.0f * 6.2831853f)));
    break;
  case logic::MoodFace::Sleepy:
    p.iris = logic::EyeColour(90, 0, 170); // purple
    p.irisLevel = 90;
    break;
  case logic::MoodFace::Curious: p.iris = logic::EyeColour(255, 130, 0); break; // amber
  case logic::MoodFace::Nervous: p.iris = logic::EyeColour(255, 210, 0); break; // yellow
  case logic::MoodFace::Calm:
  case logic::MoodFace::Count: p.iris = logic::EyeColour(255, 220, 180); break; // warm white
  }
  return p;
}

// How red the eye of EyeStyle Blink should be: a live target, more so as it
// stays and as it comes closer; all red while the turret activates or fires.
float Character::AlertGoal(uint32_t now, StateId state) const {
  if (state == StateId::Activate || state == StateId::FiringState) {
    return 1.0f;
  }
  int16_t x, y;
  if (!NearestTarget(x, y)) {
    return 0.0f;
  }
  float closeness = 1.0f;
  if (turret->radar.FirstTargetInZone() < 0) {
    // Twice the detection distance away: 0; at the edge of the zone: 1.
    float detect = (float)max<int32_t>(1, turret->settings.GetInt(SettingId::DetectMaxMm));
    closeness = (2.0f * detect - sqrtf((float)x * x + (float)y * y)) / detect;
  }
  return logic::EyeAlert(now - appearedAt, closeness) / 255.0f;
}

// ------------------------------------------------------------------ reports

String Character::Report(uint32_t now) const {
  String out = String("mood ") + ProfileName() + ": energy " + mood.energy + ", annoyance " + mood.annoyance +
               ", curiosity " + mood.curiosity + ", trust " + mood.trust + "; gesture " +
               (gesture ? gesture->name : "none") + "; moving gestures this hour " + MovesLastHour(now) + "/" +
               turret->settings.GetInt(SettingId::MoodMaxHour) +
               (turret->settings.GetBool(SettingId::MoodMoves) ? "" : " (MoodMoves off)") + "\neye: gaze " +
               String(look.x, 2) + " " + String(look.y, 2) + ", pupil " + look.pupil + ", squint " + look.squint +
               (turret->light.IsPupil() ? "" : " (LedEffect is not the pupil eye: set LedEffect 3)");
  return out;
}

void Character::WriteJson(logic::JsonWriter<String> &json, uint32_t now) const {
  json.BeginObject();
  json.Key("profile").String(ProfileName());
  json.Key("energy").Int(mood.energy);
  json.Key("annoyance").Int(mood.annoyance);
  json.Key("curiosity").Int(mood.curiosity);
  json.Key("trust").Int(mood.trust);
  json.Key("gesture").String(gesture ? gesture->name : "");
  json.Key("face").String(logic::FaceName(Face(), false)); // the face of the OLED mood page
  json.Key("moves").Bool(turret->settings.GetBool(SettingId::MoodMoves));
  json.Key("movesHour").Uint(MovesLastHour(now));
  json.Key("pupil").Bool(turret->light.IsPupil());
  json.Key("gaze").BeginArray().Float(look.x, 2).Float(look.y, 2).EndArray();
  // Strip order; ringTop / ringReverse place the eight ring LEDs (EyeTopLed, EyeReverse).
  json.Key("eye").BeginArray();
  for (uint8_t i = 0; i < logic::EYE_LEDS; i++) {
    json.Uint(levels[i]);
  }
  json.EndArray();
  json.Key("eyeRgb").BeginArray();
  for (uint8_t i = 0; i < logic::EYE_LEDS; i++) {
    char hex[8];
    snprintf(hex, sizeof(hex), "%02x%02x%02x", colours[i].r, colours[i].g, colours[i].b);
    json.String(hex);
  }
  json.EndArray();
  json.Key("style").Int(turret->settings.GetInt(SettingId::EyeStyle));
  json.Key("ringTop").Int(turret->settings.GetInt(SettingId::EyeTopLed));
  json.Key("ringReverse").Bool(turret->settings.GetBool(SettingId::EyeReverse));
  json.EndObject();
}
