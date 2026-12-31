// Mood commands: the gauges and the personality, the gestures, the pupil eye
// (control/Character, logic/MoodLogic.h, logic/GestureLogic.h, logic/EyeLogic.h).
// Dispatch and the command table: Actions.cpp.
#include "Actions.h"

#include "control/Character.h"
#include "states/StateMachine.h"

String Actions::CmdMood(const String &args) {
  Character &character = turret->character;
  uint32_t now = millis();
  if (args.length() == 0) {
    return character.Report(now);
  }
  if (args == "reset") {
    character.ResetMood();
    return character.Report(now);
  }
  for (uint8_t i = 0; i < (uint8_t)logic::MoodProfile::Count; i++) {
    if (args.equalsIgnoreCase(logic::MOOD_TRAITS[i].name)) {
      turret->settings.Set(SettingId::MoodProfile, (int32_t)i);
      return String("MoodProfile = ") + logic::MOOD_TRAITS[i].name + " (saved; the gauges start again from its levels)";
    }
  }
  return "usage: mood [reset | off|normal|grumpy|curious|sleepy|diva|nervous]";
}

String Actions::CmdGesture(const String &args) {
  if (args.length() == 0) {
    String out = "gestures (* = moves the wings or the head):";
    for (uint8_t i = 0; i < logic::GESTURE_COUNT; i++) {
      out += String(" ") + logic::GESTURES[i].name + (logic::GestureMoves(logic::GESTURES[i]) ? "*" : "");
    }
    return out;
  }
  const logic::Gesture *gesture = logic::FindGesture(args.c_str());
  if (gesture == nullptr) {
    return "unknown gesture \"" + args + "\" (gesture: the list)";
  }
  if (logic::GestureMoves(*gesture)) {
    if (turret->board.IsServoLimited()) {
      return "refused: this gesture moves several servos (power full first)";
    }
    if (!turret->motion.CanDeploy()) {
      return "refused: turret not upright";
    }
  }
  stateMachine->PlayGesture(gesture, StateId::Manual);
  return String("gesture ") + gesture->name + " (then Manual; resume to go back to Idle)";
}

String Actions::CmdEye(const String &args) {
  Character &character = turret->character;
  uint32_t now = millis();
  String rest;
  String verb = FirstWord(args, rest);
  if (verb.length() == 0) {
    return character.Report(now);
  }
  if (verb == "off") {
    character.EyeRelease();
    return "eye: back to its own life";
  }
  String note = turret->light.IsPupil() ? "" : " (LedEffect is not the pupil eye: set LedEffect 3 to see it)";
  if (verb == "led") {
    int led = rest.toInt();
    if (rest.length() == 0 || led < 0 || led > 8) {
      return "usage: eye led <0..8> (0..7 around, 8 the centre)";
    }
    character.EyeLed((int8_t)led, now);
    return "eye: LED " + String(led) +
           " alone for 20 s; the top one is EyeTopLed, the next clockwise one EyeTopLed+1 "
           "(else EyeReverse)" +
           note;
  }
  if (verb == "lid") {
    int percent = rest.toInt();
    if (rest.length() == 0 || percent < 0 || percent > 100) {
      return "usage: eye lid <0..100> (% of the upper lid down, for 20 s)";
    }
    character.EyeLid((uint8_t)percent, now);
    return "eye: lid " + String(percent) + " % down for 20 s" + note;
  }
  if (verb == "style") {
    static const char *const names[] = {"pupil", "iris", "dark", "lids", "centre", "blink"};
    int style = -1;
    for (int i = 0; i < 6; i++) {
      if (rest.equalsIgnoreCase(names[i]) || rest == String(i)) {
        style = i;
      }
    }
    if (style < 0) {
      return "usage: eye style 0..5 | pupil | iris | dark | lids | centre | blink";
    }
    turret->settings.Set(SettingId::EyeStyle, (int32_t)style);
    return String("EyeStyle = ") + style + " (" + names[style] + ", saved)" + note;
  }
  if (verb == "look") {
    String yText;
    String xText = FirstWord(rest, yText);
    if (xText.length() == 0) {
      return "usage: eye look <x> <y> (-100..100, seen from the front: + = viewer's right, up)";
    }
    float x = constrain(xText.toInt(), -100, 100) / 100.0f;
    float y = constrain(yText.toInt(), -100, 100) / 100.0f;
    character.EyeLookAt(x, y, now);
    return "eye: looking at " + String(x, 2) + " " + String(y, 2) + " for 20 s" + note;
  }
  return "usage: eye [look <x> <y> | lid <0..100> | led <0..8> | style <0..5> | off]";
}
