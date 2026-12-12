// Hardware test commands: servos, wings, guns, LEDs, voice, calibration and
// the sensor reports. Dispatch and the command table: Actions.cpp.
#include "Actions.h"

#include "board/Log.h"
#include "board/Power.h"
#include "logic/CycleLogic.h"
#include "logic/ServoLogic.h"
#include "pins.h"
#include "states/StateMachine.h"

namespace {
const ulong TRIM_TEST_MS = 2000; // plan §10.4: trim slider stops after 2 s
const ulong RADAR_ALIVE_MS = 3000;

const char *Bool(bool value) {
  return value ? "true" : "false";
}

const char *PositionName(WingPosition position) {
  switch (position) {
  case WingPosition::Open: return "open";
  case WingPosition::Closed: return "closed";
  default: return "between";
  }
}
} // namespace

// ------------------------------------------------------------------ reports

String Actions::CmdImu(const String &) {
  Motion &motion = turret->motion;
  if (!motion.IsAvailable()) {
    return "IMU not available";
  }
  const sensors_vec_t &g = motion.GetAcceleration();
  const sensors_vec_t &r = motion.GetGyro();
  return "gravity " + String(g.x, 2) + " " + String(g.y, 2) + " " + String(g.z, 2) + " m/s2, dominant axis " +
         String(motion.DominantAxis()) + ", ImuUpAxis " + String(turret->settings.GetInt(SettingId::ImuUpAxis)) +
         ", upright " + Bool(motion.IsUpright()) + "\ngyro " + String(r.x, 3) + " " + String(r.y, 3) + " " +
         String(r.z, 3) + " rad/s, " + String(motion.GetTemperature(), 1) + " C";
}

String Actions::CmdHall(const String &) {
  Power::On(Rail::Hall); // v2: the sensors may be off between wing moves
  Wing &left = turret->gantry.GetWingLeft();
  Wing &right = turret->gantry.GetWingRight();
  return "left " + String(left.ReadHall()) + " (" + PositionName(left.ReadPosition()) + "), right " +
         String(right.ReadHall()) + " (" + PositionName(right.ReadPosition()) + ")" +
         (turret->gantry.HasHallFault() ? ", FAULT" : "");
}

String Actions::CmdInputs(const String &) {
  // Raw levels (bring-up step C, factory reset gesture): all active low.
  auto level = [](uint8_t pin) {
    return "(IO" + String(pin) + "): " + (digitalRead(pin) == LOW ? "pressed/closed" : "released/open");
  };
  String text = "PROG " + level(PIN_PROG) + ", SW1 " + level(PIN_BENCH_MODE);
  if (BOARD_HAS_BUTTONS) {
    text += ", button A " + level(PIN_BUTTON_A) + ", button B " + level(PIN_BUTTON_B);
  }
  if (PIN_BUTTON_EXT != PIN_ABSENT) { // active high
    text += ", remote button J20 (IO" + String(PIN_BUTTON_EXT) +
            "): " + (digitalRead(PIN_BUTTON_EXT) == HIGH ? "pressed" : "released");
  }
  return text;
}

// ------------------------------------------------------------------ servos

// Debug mode with a weak supply: a single servo attached at a time (D1).
void Actions::LimitToChannel(uint8_t index) {
  if (!turret->board.IsServoLimited()) {
    return;
  }
  for (uint8_t i = 0; i < Gantry::CHANNEL_COUNT; i++) {
    if (i != index) {
      turret->gantry.GetChannel(i).Release("one servo at a time");
    }
  }
}

String Actions::CmdServo(const String &args) {
  String valueText;
  String name = FirstWord(args, valueText);
  int index = Gantry::ChannelIndex(name);
  if (index < 0 || valueText.length() == 0) {
    return "usage: servo <0-5|rotz|rotx|gunl|gunr|wingl|wingr> <angle|us|off>";
  }
  ServoChannel &channel = turret->gantry.GetChannel(index);
  if (valueText == "off") {
    channel.Release("servo off command");
    return String(channel.GetName()) + " released";
  }
  LimitToChannel(index);
  int value = valueText.toInt();
  if (value >= 0 && value <= 180) {
    channel.SetAngle(value);
  } else if (value >= 500 && value <= 2400) {
    channel.SetMicroseconds(value);
  } else {
    return "value: angle 0..180 or pulse 500..2400 us";
  }
  return String(channel.GetName()) + " -> " + String(channel.GetMicroseconds()) + " us" +
         (channel.IsAttached() ? "" : " (attaching)");
}

String Actions::CmdServos(const String &args) {
  if (args != "off") {
    return "usage: servos off";
  }
  CancelLabTests();
  turret->gantry.DetachAll();
  return "all servos released";
}

String Actions::WingOrGun(bool isWing, const String &args) {
  String what;
  String side = FirstWord(args, what);
  const char *usage = isWing ? "usage: wing left|right open|close" : "usage: gun left|right extend|retract";
  if (side != "left" && side != "right") {
    return usage;
  }
  Wing &wing = side == "left" ? turret->gantry.GetWingLeft() : turret->gantry.GetWingRight();
  // Gantry channels: 2 / 3 = guns, 4 / 5 = wings (left, right).
  uint8_t channel = (isWing ? 4 : 2) + (side == "left" ? 0 : 1);
  if (isWing && (what == "open" || what == "close")) {
    if (what == "open" && !turret->motion.CanDeploy()) {
      return "refused: turret not upright";
    }
    LimitToChannel(channel);
    if (what == "open") {
      wing.Open();
    } else {
      wing.Home();
    }
    return "wing " + side + (what == "open" ? ": opening" : ": closing");
  }
  if (!isWing && (what == "extend" || what == "retract")) {
    LimitToChannel(channel);
    if (what == "extend") {
      wing.GetGun().Extend();
    } else {
      wing.GetGun().Retract();
    }
    return "gun " + side + (what == "extend" ? ": out" : ": in");
  }
  return usage;
}

String Actions::CmdWing(const String &args) {
  return WingOrGun(true, args);
}

String Actions::CmdGun(const String &args) {
  return WingOrGun(false, args);
}

String Actions::CmdWings(const String &args) {
  Gantry &gantry = turret->gantry;
  if (args == "open") {
    if (!turret->motion.CanDeploy()) {
      return "refused: turret not upright";
    }
    gantry.OpenWings();
    return "opening wings";
  }
  if (args == "close") {
    gantry.GetWingLeft().Home();
    gantry.GetWingRight().Home();
    return "closing wings";
  }
  return "usage: wings open|close";
}

String Actions::CmdGuns(const String &args) {
  Gantry &gantry = turret->gantry;
  if (args == "extend") {
    gantry.GetWingLeft().GetGun().Extend();
    gantry.GetWingRight().GetGun().Extend();
    return "extending guns";
  }
  if (args == "retract") {
    gantry.GetWingLeft().GetGun().Retract();
    gantry.GetWingRight().GetGun().Retract();
    return "retracting guns";
  }
  return "usage: guns extend|retract";
}

// ------------------------------------------------------------------ darts

String Actions::DartsReport() {
  static const char *const names[4] = {"left top", "left bottom", "right top", "right bottom"};
  uint8_t loaded = turret->stats.GetDartsLoaded();
  String out =
      "darts (GunType " + String(turret->gantry.GetWingLeft().GetGun().HasDarts() ? "darts" : "barrels") + "): loaded";
  uint8_t count = 0;
  for (uint8_t i = 0; i < 4; i++) {
    if (loaded & (1 << i)) {
      out += String(count ? ", " : " ") + names[i];
      count++;
    }
  }
  if (count == 0) {
    out += " none";
  }
  return out + " (" + String(count) + "/4), fired in all " + String(turret->stats.GetDartsFired());
}

// fire [top|bottom|both [left|right|both] [force]]: the dart cannon. Refused
// while the wing is closed (the dart would hit the shell) unless "force" (bench
// test of a cannon without its wing); one wing at a time on a weak supply.
String Actions::CmdFire(const String &args) {
  const char *usage = "usage: fire [top|bottom|both [left|right|both] [force]]";
  if (args.length() == 0) {
    return DartsReport();
  }
  String rest;
  String what = FirstWord(args, rest);
  String force;
  String side = FirstWord(rest, force);
  if (side.length() == 0 || side == "force") {
    force = side;
    side = "both";
  }
  bool top = what == "top" || what == "both";
  bool bottom = what == "bottom" || what == "both";
  bool left = side == "left" || side == "both";
  bool right = side == "right" || side == "both";
  if (!(top || bottom) || !(left || right) || (force.length() > 0 && force != "force")) {
    return usage;
  }
  Gantry &gantry = turret->gantry;
  if (!gantry.GetWingLeft().GetGun().HasDarts()) {
    return "refused: the guns are barrels (set GunType darts)";
  }
  if (left && right && turret->board.IsServoLimited()) {
    return "refused: one servo at a time (power full first, or fire one wing)";
  }
  if (force.length() == 0) {
    String closed;
    if (left && !gantry.GetWingLeft().IsOpen()) {
      closed += " left";
    }
    if (right && !gantry.GetWingRight().IsOpen()) {
      closed += " right";
    }
    if (closed.length() > 0) {
      return "refused: wing" + closed + " not open (wings open first, or add force)";
    }
  }
  Gun::Shot shot = top && bottom ? Gun::Shot::Both : top ? Gun::Shot::Top : Gun::Shot::Bottom;
  // Gantry channels: 2 / 3 = guns left / right.
  LimitToChannel(left ? 2 : 3);
  if (left) {
    gantry.GetWingLeft().GetGun().Fire(shot);
  }
  if (right) {
    gantry.GetWingRight().GetGun().Fire(shot);
  }
  turret->stats.FireDarts(logic::DartMask(top, bottom, left, right));
  turret->audio.ShootAudio.Begin();
  shotStopAt = millis() + 400;
  shotPending = true;
  return "fire " + what + " " + side + ". " + DartsReport();
}

String Actions::CmdReload(const String &args) {
  bool left = args.length() == 0 || args == "left";
  bool right = args.length() == 0 || args == "right";
  if (!left && !right) {
    return "usage: reload [left|right]";
  }
  turret->stats.LoadDarts(logic::DartMask(true, true, left, right));
  return DartsReport();
}

String Actions::CmdTrim(const String &args) {
  String valueText;
  String side = FirstWord(args, valueText);
  if ((side != "left" && side != "right") || valueText.length() == 0) {
    return "usage: trim left|right <-200..200 us>";
  }
  Wing &wing = side == "left" ? turret->gantry.GetWingLeft() : turret->gantry.GetWingRight();
  wing.TestStop(valueText.toInt(), TRIM_TEST_MS);
  return "wing " + side + " at 1500 " + (valueText.toInt() >= 0 ? "+ " : "- ") + String(abs(valueText.toInt())) +
         " us for 2 s (not saved: set WingTrimL/R)";
}

// ------------------------------------------------------------------ LEDs

String Actions::CmdLed(const String &args) {
  String colorText;
  String strip = FirstWord(args, colorText);
  if (strip == "pattern" && colorText == "bit") {
    turret->light.SetBitPattern(true);
    return "LED pattern: ring LED 1 = red 0x80, all else 0 (9th bit of 24 set, GRB order); \"led off\" to leave";
  }
  uint8_t mask = strip == "ring" ? 1 : strip == "left" ? 2 : strip == "right" ? 4 : strip == "all" ? 7 : 0;
  if (strip == "off" || colorText == "off") {
    turret->light.ClearTest();
    return "LED test off";
  }
  if (strip == "rainbow") {
    strip = "all";
    mask = 7;
    colorText = "rainbow";
  }
  if (mask != 0 && colorText == "rainbow") {
    turret->light.SetRainbow(mask);
    return "LED " + strip + " = moving rainbow; \"led off\" to leave";
  }
  if (mask == 0 || colorText.length() != 6) {
    return "usage: led ring|left|right|all <RRGGBB|rainbow|off>, led rainbow";
  }
  uint32_t rgb = strtoul(colorText.c_str(), nullptr, 16);
  turret->light.SetTestColor(mask, CRGB(rgb));
  return "LED " + strip + " = #" + colorText;
}

// ------------------------------------------------------------------ voice

// voice: the categories and their file counts; voice <name>: a random line of
// it; voice stop.
String Actions::CmdVoice(const String &args) {
  Audio &audio = turret->audio;
  bool enabled = turret->settings.GetBool(SettingId::Voices);
  if (args.length() == 0) {
    String out = String("voice lines ") + (enabled ? "on" : "off (set Voices true)") + ":";
    for (int i = 0; i < (int)Voice::Count; i++) {
      out += String(" ") + Audio::VoiceName((Voice)i) + " " + String(audio.VoiceFileCount((Voice)i));
    }
    if (audio.IsVoicePlaying()) {
      out += String("\nplaying ") + audio.CurrentVoiceFile();
    }
    return out + "\nusage: voice <name> | voice stop";
  }
  if (args == "stop") {
    audio.StopVoice();
    return "voice stopped";
  }
  if (args == "rescan") {
    audio.CountVoiceFiles(); // after an upload or a deletion from the web API
    return CmdVoice("");
  }
  Voice voice;
  if (!Audio::VoiceFromName(args.c_str(), voice)) {
    return "unknown voice \"" + args + "\" (voice lists them)";
  }
  if (audio.PlayVoice(voice)) {
    return String("voice ") + Audio::VoiceName(voice) + ": " + audio.CurrentVoiceFile();
  }
  if (!enabled) {
    return "refused: voice lines are off (set Voices true)";
  }
  if (audio.VoiceFileCount(voice) == 0) {
    return String("refused: no MP3 for ") + Audio::VoiceName(voice) + " on LittleFS (pio run -t uploadfs)";
  }
  if (audio.IsPlaying()) {
    return "refused: the gunshot or a tone is playing";
  }
  return "refused: audio not running or no memory for the decoder (log)";
}

// ------------------------------------------------------------------ calibration

// Calibration without the web page (debug menu, console):
//   cal hall left|right open|closed   captures the present Hall value (RAM)
//   cal hall save                      thresholds at 25 % / 75 % between the two, saved
//   cal imu                            the turret stands upright: saves the dominant axis
String Actions::CmdCal(const String &args) {
  String rest;
  String what = FirstWord(args, rest);
  if (what == "imu") {
    uint8_t axis = turret->motion.DominantAxis();
    if (!turret->motion.IsAvailable() || axis == 0) {
      return "refused: no IMU reading";
    }
    turret->settings.Set(SettingId::ImuUpAxis, (int32_t)axis);
    return "ImuUpAxis = " + String(axis);
  }
  if (what != "hall") {
    return "usage: cal hall left|right open|closed | cal hall save | cal hall auto left|right | cal imu";
  }
  String position;
  String side = FirstWord(rest, position);
  if (side == "auto") {
    return StartHallAuto(position);
  }
  if (side == "save") {
    String done;
    for (uint8_t s = 0; s < 2; s++) {
      if (!hallCaptured[s][0] || !hallCaptured[s][1]) {
        continue;
      }
      int32_t open = hallCapture[s][0];
      int32_t closed = hallCapture[s][1];
      if (abs(open - closed) < 200) {
        return String(s == 0 ? "left" : "right") + ": open and closed too close";
      }
      turret->settings.Set(s == 0 ? SettingId::HallOpenL : SettingId::HallOpenR,
                           (int32_t)(closed + (open - closed) * 3 / 4));
      turret->settings.Set(s == 0 ? SettingId::HallCloseL : SettingId::HallCloseR,
                           (int32_t)(closed + (open - closed) / 4));
      done += s == 0 ? "L " : "R ";
    }
    if (done.length() == 0) {
      return "capture open and closed first";
    }
    ApplyAllSettings();
    return "Hall saved: " + done;
  }
  if ((side != "left" && side != "right") || (position != "open" && position != "closed")) {
    return "usage: cal hall left|right open|closed | cal hall save | cal imu";
  }
  uint8_t s = side == "left" ? 0 : 1;
  uint8_t p = position == "open" ? 0 : 1;
  Wing &wing = s == 0 ? turret->gantry.GetWingLeft() : turret->gantry.GetWingRight();
  Power::On(Rail::Hall); // v2: the sensors may be off between wing moves
  hallCapture[s][p] = wing.ReadHall();
  hallCaptured[s][p] = true;
  return side + " " + position + " = " + String(hallCapture[s][p]);
}

// ------------------------------------------------------------------ aim test

namespace {
const ulong AIM_SAMPLE_MS = 600;   // averaging window of the target angle
const ulong AIM_SETTLE_MS = 1500;  // the rotation reaches +20 deg (ramp on a weak supply)
const int AIM_TEST_DEG = 20;       // the turn
const float AIM_DECIDE_DEG = 8.0f; // less change than this: no decision
} // namespace

// aim test: with the radar on the turning head, turning +20 deg must take
// 20 deg off the angle of a fixed target. The sign of the change seen decides
// AimZInvert; a change too small (target lost, radar fixed to the base) decides nothing.
String Actions::StartAimTest() {
  String error;
  if (!EnterTestMode(error)) {
    return error;
  }
  if (turret->radar.GetTargetCount() == 0 || !turret->radar.IsAlive(RADAR_ALIVE_MS)) {
    return "refused: no radar target (stand still in front of the turret, or: radar sim 1000 2000)";
  }
  CancelLabTests();
  LimitToChannel(0); // rotation Z
  aimTestPhase = AimTestPhase::Before;
  aimTestAt = millis();
  aimTestSum = 0;
  aimTestSamples = 0;
  return "aim test: measuring, then turning " + String(AIM_TEST_DEG) + " deg (result in the log)";
}

void Actions::UpdateAimTest(ulong now) {
  if (aimTestPhase == AimTestPhase::Off) {
    return;
  }
  Radar &radar = turret->radar;
  const RadarTarget &target = radar.GetTarget(0);
  switch (aimTestPhase) {
  case AimTestPhase::Before:
  case AimTestPhase::After:
    if (target.available) {
      aimTestSum += logic::AimAngleDeg(target.x, target.y, 90.0f);
      aimTestSamples++;
    }
    if (now - aimTestAt < AIM_SAMPLE_MS) {
      return;
    }
    if (aimTestSamples == 0) {
      Log.println("aim test: target lost, no decision");
      turret->gantry.SetRotationZ(0, true);
      aimTestPhase = AimTestPhase::Off;
      return;
    }
    if (aimTestPhase == AimTestPhase::Before) {
      aimTestBefore = aimTestSum / aimTestSamples;
      Log.printf("aim test: target at %.1f deg, turning %+d deg\n", (double)aimTestBefore, AIM_TEST_DEG);
      turret->gantry.SetRotationZ(AIM_TEST_DEG, true);
      aimTestPhase = AimTestPhase::Turning;
      aimTestAt = now;
      return;
    }
    {
      float after = aimTestSum / aimTestSamples;
      float change = after - aimTestBefore;
      turret->gantry.SetRotationZ(0, true);
      aimTestPhase = AimTestPhase::Off;
      if (fabsf(change) < AIM_DECIDE_DEG) {
        Log.printf("aim test: target now at %.1f deg (change %.1f): no decision (radar not on the turning head, "
                   "or target moved)\n",
                   (double)after, (double)change);
        return;
      }
      // The angle must go down when the head turns towards +x. It went up:
      // the servo turns the other way, flip the setting.
      bool invert = turret->settings.GetBool(SettingId::AimZInvert);
      bool right = change < 0;
      if (!right) {
        invert = !invert;
        turret->settings.Set(SettingId::AimZInvert, invert);
        ApplyAllSettings();
      }
      Log.printf("aim test: target now at %.1f deg (change %.1f): rotation %s, AimZInvert = %s\n", (double)after,
                 (double)change, right ? "right way" : "the other way, corrected", invert ? "true" : "false");
    }
    return;
  case AimTestPhase::Turning:
    if (now - aimTestAt < AIM_SETTLE_MS) {
      return;
    }
    aimTestPhase = AimTestPhase::After;
    aimTestAt = now;
    aimTestSum = 0;
    aimTestSamples = 0;
    return;
  default: return;
  }
}

// ------------------------------------------------------------------ cal hall auto

namespace {
const ulong HALL_AUTO_SAMPLE_MS = 50;
const ulong HALL_AUTO_MIN_MS = 400;      // the wing has started moving
const ulong HALL_AUTO_TIMEOUT_MS = 3000; // like the wing timeout, with margin
const uint16_t HALL_AUTO_STABLE = 15;    // spread of the last 8 samples at an end
} // namespace

String Actions::StartHallAuto(const String &side) {
  if (side != "left" && side != "right") {
    return "usage: cal hall auto left|right";
  }
  String error;
  if (!EnterTestMode(error)) {
    return error;
  }
  Wing &wing = side == "left" ? turret->gantry.GetWingLeft() : turret->gantry.GetWingRight();
  if (wing.HasHallFault()) {
    return "refused: Hall sensor fault on this wing";
  }
  CancelLabTests();
  hallAutoLeft = side == "left";
  LimitToChannel(hallAutoLeft ? 4 : 5);
  hallAutoPhase = HallAutoPhase::Opening;
  hallAutoAt = millis();
  hallAutoSampleAt = 0;
  hallAutoCount = 0;
  wing.Jog(true);
  return "cal hall auto " + side + ": opening until the value settles, then closing (result in the log)";
}

void Actions::UpdateHallAuto(ulong now) {
  if (hallAutoPhase == HallAutoPhase::Off) {
    return;
  }
  Wing &wing = hallAutoLeft ? turret->gantry.GetWingLeft() : turret->gantry.GetWingRight();
  if (now - hallAutoSampleAt < HALL_AUTO_SAMPLE_MS) {
    return;
  }
  hallAutoSampleAt = now;
  uint16_t value = wing.GetLastHall();
  hallAutoRecent[hallAutoCount % 8] = value;
  hallAutoCount++;
  bool settled = false;
  if (hallAutoCount >= 8 && now - hallAutoAt >= HALL_AUTO_MIN_MS) {
    uint16_t low = 4095, high = 0;
    for (uint8_t i = 0; i < 8; i++) {
      low = min(low, hallAutoRecent[i]);
      high = max(high, hallAutoRecent[i]);
    }
    settled = high - low <= HALL_AUTO_STABLE;
  }
  bool timedOut = now - hallAutoAt >= HALL_AUTO_TIMEOUT_MS;
  if (!settled && !timedOut) {
    return;
  }
  uint8_t s = hallAutoLeft ? 0 : 1;
  const char *side = hallAutoLeft ? "left" : "right";
  if (hallAutoPhase == HallAutoPhase::Opening) {
    hallCapture[s][0] = value;
    hallCaptured[s][0] = true;
    Log.printf("cal hall auto %s: open end at %u (%s), closing\n", side, value, settled ? "settled" : "timeout");
    hallAutoPhase = HallAutoPhase::Closing;
    hallAutoAt = now;
    hallAutoCount = 0;
    wing.Jog(false);
    return;
  }
  hallCapture[s][1] = value;
  hallCaptured[s][1] = true;
  wing.StopJog(false);
  hallAutoPhase = HallAutoPhase::Off;
  Log.printf("cal hall auto %s: closed end at %u (%s)\n", side, value, settled ? "settled" : "timeout");
  Log.println(CmdCal("hall save"));
}
