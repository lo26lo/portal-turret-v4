#include "ActivateState.h"
#include "StateMachine.h"
#include "board/Log.h"
#include "logic/CycleLogic.h"

void ActivateState::OnActivate() {
  BaseState::OnActivate();
  // One cycle = one deployment, however many bursts follow; the history keeps
  // the target that started it (none for a demo cycle).
  int8_t target = turret->radar.FirstTargetInZone();
  const RadarTarget *t = target >= 0 ? &turret->radar.GetTarget(target) : nullptr;
  turret->stats.CountCycle(t ? t->x : 0, t ? t->y : 0);
  sequence.Begin(millis());
  // FastCms: a target coming fast gets the alarm line, and the burst does not
  // wait for the line to end (the turret is "angry").
  fast = t != nullptr && logic::IsFastTarget(t->speed, turret->settings.GetInt(SettingId::FastCms));
  if (fast) {
    Log.printf("Activate: fast target (%d cm/s), alarm\n", t->speed);
  }
  turret->audio.PlayVoice(fast ? Voice::Alarm : Voice::Activate);
  turret->gantry.OpenWings();
}

void ActivateState::Update(ulong deltaTime) {
  Gantry &gantry = turret->gantry;
  logic::ActivateInputs in;
  in.wingsOpen = gantry.WingsOpen();
  in.wingBlocked = gantry.WingBlocked();
  in.voicePlaying = !fast && turret->audio.IsVoicePlaying();
  in.now = millis();
  switch (sequence.Step(in)) {
  case logic::ActivateAction::ExtendGuns:
    gantry.GetWingLeft().GetGun().Extend();
    gantry.GetWingRight().GetGun().Extend();
    break;
  case logic::ActivateAction::StartFiring: stateMachine->GoToState(StateId::FiringState); break;
  case logic::ActivateAction::Retire:
    Log.println("Activate: a wing did not open, retiring");
    stateMachine->GoToState(StateId::Disengage);
    break;
  case logic::ActivateAction::Wait: break;
  }
}
