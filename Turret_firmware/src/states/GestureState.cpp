#include "GestureState.h"

#include "StateMachine.h"
#include "board/Log.h"
#include "control/Character.h"

void GestureState::OnActivate() {
  BaseState::OnActivate();
  gesture = pending;
  pending = nullptr;
  finished = false;
  headMoved = false;
  if (gesture == nullptr) {
    return; // Update() goes back at once
  }
  uint32_t now = millis();
  moves = logic::GestureMoves(*gesture);
  turret->character.GestureStarted(*gesture, now);
  player.Begin(*gesture, now);
}

void GestureState::OnDeactivate() {
  BaseState::OnDeactivate();
  // Interrupted (fault, a command): the eye goes back to its own life.
  if (gesture != nullptr && !finished) {
    finished = true;
    turret->character.GestureEnded(*gesture, logic::GestureOutcome::Done, millis());
  }
}

void GestureState::Update(ulong deltaTime) {
  uint32_t now = millis();
  if (gesture == nullptr) {
    stateMachine->GoToState(returnTo);
    return;
  }
  // Picked up or tipped in the middle: nothing moves any more.
  if (moves && !turret->motion.CanDeploy()) {
    Log.printf("Gesture %s: turret not upright, stopped\n", gesture->name);
    Finish(logic::GestureOutcome::Done, now);
    return;
  }
  logic::GestureStep step;
  // Several steps can start in the same loop (eye, voice, then the wings).
  while (player.Next(now, turret->gantry.WingsMoving(), step)) {
    Perform(step, now);
  }
  if (player.Finished()) {
    Finish(player.Outcome(), now);
  }
}

void GestureState::Perform(const logic::GestureStep &step, uint32_t now) {
  Gantry &gantry = turret->gantry;
  Character &character = turret->character;
  float headLimit = turret->settings.GetInt(SettingId::MoodHeadDeg);
  switch (step.op) {
  case logic::GestureOp::Wings: {
    bool left = gantry.GetWingLeft().MoveTo((uint8_t)constrain(step.a, 0, 100));
    bool right = gantry.GetWingRight().MoveTo((uint8_t)constrain(step.b, 0, 100));
    if (!left || !right) {
      Log.printf("Gesture %s: no partial wing position without a calibrated Hall sensor\n", gesture->name);
    }
    break;
  }
  case logic::GestureOp::Head: {
    float z = step.a * headLimit / 100.0f;
    gantry.SetRotationZ((int)lroundf(z), true);
    gantry.SetRotationX(step.b, true);
    character.SetHeadDeg(z);
    headMoved = true;
    break;
  }
  case logic::GestureOp::HeadTarget:
  case logic::GestureOp::HeadAway: {
    float angle;
    if (!character.TargetAngle(angle)) {
      break; // nobody to look at (or away from)
    }
    float reach = step.a * headLimit / 100.0f;
    float z = angle >= 0 ? min(angle, reach) : max(angle, -reach);
    if (step.op == logic::GestureOp::HeadAway) {
      z = angle >= 0 ? -reach : reach;
    }
    gantry.SetRotationZ((int)lroundf(z), true);
    character.SetHeadDeg(z);
    headMoved = true;
    break;
  }
  case logic::GestureOp::Gaze:
    character.GestureGaze(Character::Gaze::Fixed, step.a / 100.0f, step.b / 100.0f, step.c);
    break;
  case logic::GestureOp::GazeTarget: character.GestureGaze(Character::Gaze::Target, 0, 0, step.c); break;
  case logic::GestureOp::GazeAway: character.GestureGaze(Character::Gaze::Away, 0, 0, step.c); break;
  case logic::GestureOp::Squint: character.GestureSquint((uint8_t)(constrain(step.a, 0, 100) * 255 / 100)); break;
  case logic::GestureOp::Blink: character.GestureBlink(now); break;
  case logic::GestureOp::Wander: character.GestureGaze(Character::Gaze::Own, 0, 0, 128); break;
  case logic::GestureOp::Voice: turret->audio.PlayVoice((Voice)step.a); break;
  case logic::GestureOp::Wait:
  case logic::GestureOp::End: break;
  }
}

void GestureState::Finish(logic::GestureOutcome outcome, uint32_t now) {
  finished = true;
  turret->character.GestureEnded(*gesture, outcome, now);
  // Fire: the wings may already be open, Activate goes on from there (only from Idle:
  // a gesture tried from the console never starts a cycle).
  if (outcome == logic::GestureOutcome::Fire && returnTo == StateId::Idle && turret->motion.CanDeploy()) {
    stateMachine->GoToState(StateId::Activate);
    return;
  }
  if (moves) {
    Gantry &gantry = turret->gantry;
    gantry.GetWingLeft().MoveTo(0);
    gantry.GetWingRight().MoveTo(0);
    if (headMoved) {
      gantry.SetRotationZ(0, true);
      gantry.SetRotationX(0, true);
    }
  }
  stateMachine->GoToState(returnTo);
}
