#include "control/Sleep.h"
#include "board/Log.h"
#include "BootState.h"
#include "StateMachine.h"

void BootState::OnActivate() {
  BaseState::OnActivate();
  sequence.Begin(millis());
}

void BootState::Update(ulong deltaTime) {
  Board &board = turret->board;
  Gantry &gantry = turret->gantry;
  logic::BootInputs in;
  in.powerFault = board.IsPowerFault();
  // D1 debug mode (one servo at a time) and D5 reduced mode: no servo is
  // attached automatically; a patrol from the deep sleep (F2.6) neither.
  in.servosAllowed = !board.IsServoLimited() && !board.IsReducedMode();
  in.quietBoot = Sleep::IsQuietBoot();
  in.attachPending = gantry.HasPendingAttach();
  in.homing = gantry.IsHoming();
  in.now = millis();
  switch (sequence.Step(in)) {
  case logic::BootAction::Wait: break;
  case logic::BootAction::Fault:
    Log.println("Boot: PWR_FLT low, sequence stopped");
    stateMachine->GoToState(StateId::Fault);
    break;
  case logic::BootAction::StartAttach:
    // Step 11: rotate Z, rotate X (centred), gun left, gun right (retracted).
    gantry.StartBoot();
    break;
  case logic::BootAction::Home:
    // Step 12: wings closed unless the Hall sensors say so (attached in turn).
    gantry.Home();
    break;
  case logic::BootAction::Finish:
    if (!in.servosAllowed) {
      Log.println(board.IsReducedMode() ? "Boot: reduced mode, servos not attached"
                                        : "Boot: debug mode, servos not attached");
    } else if (in.quietBoot) {
      Log.println("Boot: patrol, servos not attached");
    }
    Finish();
    break;
  }
}

void BootState::Finish() {
  Board &board = turret->board;
  board.BootDone();
  Log.printf("Boot: done in %lu ms\n", millis());
  // Bench and reduced modes keep the state machine stopped (Manual does nothing).
  if (board.IsBenchMode() || board.IsReducedMode()) {
    stateMachine->GoToState(StateId::Manual);
  } else {
    stateMachine->GoToState(StateId::Idle);
  }
}
