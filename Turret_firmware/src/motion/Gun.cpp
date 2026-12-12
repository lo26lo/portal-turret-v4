#include "Gun.h"
#include "logic/ServoLogic.h"
#include "pins.h"

const int EXTEND_ANGLE = 160;
const ulong HOLD_MS = 500;

Gun::Gun(int servoPinIn)
    : servoPin(servoPinIn), channel(servoPinIn, servoPinIn == PIN_GUN_LEFT ? "gun left" : "gun right") {}

void Gun::ApplySettings(Settings *settingsIn, bool leftWing) {
  settings = settingsIn;
  left = leftWing;
  darts = settings != nullptr && settings->GetInt(SettingId::GunType) == 1;
}

void Gun::Extend() {
  if (darts) {
    Retract(); // nothing slides out: the cam stays at its neutral
    return;
  }
  if (servoPin == PIN_GUN_LEFT) {
    channel.SetAngle(EXTEND_ANGLE);
  } else {
    channel.SetAngle(180 - EXTEND_ANGLE);
  }
}

void Gun::Retract() {
  if (darts) {
    fireState = FireState::Off;
    channel.SetAngle(settings->GetInt(SettingId::GunNeutral));
    return;
  }
  channel.SetAngle(90);
}

bool Gun::Fire(Shot shot) {
  if (!darts) {
    return false;
  }
  SettingId id = shot == Shot::Top      ? SettingId::GunTopDeg
                 : shot == Shot::Bottom ? SettingId::GunBottomDeg
                                        : SettingId::GunBothDeg;
  channel.SetAngle(logic::DartServoAngle(settings->GetInt(SettingId::GunNeutral), settings->GetInt(id), left));
  fireState = FireState::Moving;
  return true;
}

void Gun::Update(ulong now) {
  if (fireState != FireState::Off) {
    if (!channel.IsAttached() && !channel.IsAttachPending()) {
      fireState = FireState::Off; // released by someone else (fault, "servos off")
    } else if (fireState == FireState::Moving && channel.IsAttached() &&
               channel.GetSentMicroseconds() == channel.GetMicroseconds()) {
      // The pulse is at the fire angle (attached late, or at the end of a ramp): hold from now.
      fireState = FireState::Holding;
      holdingSince = now;
    } else if (fireState == FireState::Holding &&
               (long)(now - holdingSince) >= settings->GetInt(SettingId::GunFireMs)) {
      fireState = FireState::Off;
      channel.SetAngle(settings->GetInt(SettingId::GunNeutral));
    }
    return; // never released in the middle of a shot
  }
  // Signed: the activity time can be a little later than "now" (see Gantry::ReleaseIdleRotation).
  if (channel.IsAttached() && (long)(now - channel.LastActivityAt()) >= (long)HOLD_MS) {
    channel.Release("gun hold time");
  }
}

void Gun::Detach() {
  fireState = FireState::Off;
  channel.Release("gun detach");
}
