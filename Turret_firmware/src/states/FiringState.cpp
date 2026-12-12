#include "FiringState.h"
#include "StateMachine.h"
#include "logic/CycleLogic.h"

namespace {
// Rotation Z bound while aiming (the radar sees +-60 deg).
const float AIM_MAX_DEG = 60.0f;
const float AIM_ALPHA = 0.25f; // share of the way to the target per loop
} // namespace

float FiringState::lastAimDeg = 0;

void FiringState::OnActivate() {
  BaseState::OnActivate();
  startedAt = millis();
  aimDeg = lastAimDeg; // continue from where Searching left the rotation
  turret->audio.ShootAudio.Begin();
}

void FiringState::OnDeactivate() {
  BaseState::OnDeactivate();
  turret->audio.ShootAudio.Stop(); // leaves the loop, the tail plays out
}

// B1: rotation Z follows the first target in the zone (AimZ on; the wings are
// open, so Gantry accepts the command). Shared with Searching.
void FiringState::Aim(Turret &turret, float &aimDeg) {
  Settings &settings = turret.settings;
  if (!settings.GetBool(SettingId::AimZ)) {
    return;
  }
  int8_t index = turret.radar.FirstTargetInZone();
  if (index < 0) {
    return;
  }
  const RadarTarget &target = turret.radar.GetTarget(index);
  // AimLeadMs: aim where a moving target will be (sideways move over the last frame, ~100 ms).
  int16_t x = logic::LeadX(target.x, target.previousX, (uint32_t)settings.GetInt(SettingId::AimLeadMs), 100);
  aimDeg = logic::SmoothAim(aimDeg, logic::AimAngleDeg(x, target.y, AIM_MAX_DEG), AIM_ALPHA);
  lastAimDeg = aimDeg;
  turret.gantry.SetRotationZ((int)lroundf(aimDeg), false);
  // TiltNearDeg: rotation X "aims low" on a close target.
  float distance = sqrtf((float)target.x * target.x + (float)target.y * target.y);
  float tilt =
      logic::TiltForDistance(distance, settings.GetInt(SettingId::TiltNearMm), settings.GetInt(SettingId::TiltNearDeg));
  turret.gantry.SetRotationX((int)lroundf(tilt), false);
}

void FiringState::Update(ulong deltaTime) {
  Aim(*turret, aimDeg);
  if (logic::FiringDone(millis(), startedAt, turret->settings.GetInt(SettingId::FireMs))) {
    stateMachine->GoToState(StateId::Searching);
  }
}
