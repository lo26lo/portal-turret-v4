#include "board/Log.h"
#include "states/IdleState.h"
#include "StateMachine.h"
#include "logic/StateLogic.h"
#include "sensors/Radar.h"

namespace {
const uint32_t LIMITER_WINDOW_MS = 10 * 60 * 1000;
} // namespace

void IdleState::OnActivate() {
  BaseState::OnActivate();
  enteredAt = millis();
  restingLogged = false;
}

// Decision in logic::IdleDecision (tested natively): rest after a cycle (A2),
// a live target in the zone (A1), the turret upright, the cycle limiter.
void IdleState::Update(ulong deltaTime) {
  Settings &settings = turret->settings;
  logic::IdleInputs in;
  in.now = millis();
  in.canDeploy = turret->motion.CanDeploy();
  int8_t target = turret->radar.FirstTargetInZone();
  in.targetInZone = target >= 0;
  in.cooldownMs = (uint32_t)settings.GetInt(SettingId::CooldownMs);
  in.maxCycles = settings.GetInt(SettingId::MaxCycles10Min);
  in.recentCycles = turret->stats.CyclesInLast(LIMITER_WINDOW_MS, in.now);
  switch (logic::IdleDecision(enteredAt, in)) {
  case logic::IdleAction::Wait: break;
  case logic::IdleAction::Resting:
    if (!restingLogged) {
      restingLogged = true;
      Log.printf("Idle: %ld cycles in the last 10 min (MaxCycles10Min), resting\n", (long)in.maxCycles);
    }
    break;
  case logic::IdleAction::Fire: {
    restingLogged = false;
    const RadarTarget &t = turret->radar.GetTarget(target);
    // Friend mode: a greeting instead of a cycle, then the usual rest.
    if (turret->board.IsFriend()) {
      Log.printf("Friend at x %d mm, y %d mm: greeting\n", t.x, t.y);
      turret->audio.PlayVoice((Voice)settings.GetInt(SettingId::FriendVoice));
      enteredAt = in.now;
      break;
    }
    Log.printf("Target %d at x %d mm, y %d mm\n", target, t.x, t.y);
    stateMachine->GoToState(StateId::Activate);
    break;
  }
  }
}
