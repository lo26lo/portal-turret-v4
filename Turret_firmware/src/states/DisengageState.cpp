#include "DisengageState.h"
#include "StateMachine.h"

void DisengageState::OnActivate() {
  BaseState::OnActivate();
  turret->audio.PlayVoice(Voice::Retire);
  turret->gantry.GetWingLeft().GetGun().Retract();
  turret->gantry.GetWingRight().GetGun().Retract();
  sequence.Begin(millis());
}

void DisengageState::Update(ulong deltaTime) {
  Gantry &gantry = turret->gantry;
  logic::DisengageInputs in;
  in.wingsClosing = gantry.IsHoming();
  in.now = millis();
  switch (sequence.Step(in)) {
  case logic::DisengageAction::CloseWings:
    gantry.CloseWings(); // rotations centred, both wings towards their closed threshold
    break;
  case logic::DisengageAction::Done:
    // Debug mode (SW1): the state machine never starts a cycle by itself, so a
    // demo cycle ends stopped (Manual) instead of waiting for the radar (Idle).
    stateMachine->GoToState(turret->board.IsBenchMode() ? StateId::Manual : StateId::Idle);
    break;
  case logic::DisengageAction::Wait: break;
  }
}
