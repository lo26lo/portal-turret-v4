#pragma once

#include "BaseState.h"
#include "StateId.h"
#include "logic/GestureLogic.h"

// A mood gesture (logic/GestureLogic.h): the player says which step to do,
// this state does it on the wings (full or partial, Wing::MoveTo), the head
// (rotations Z / X, at most MoodHeadDeg), the eye (control/Character) and the
// voice. At the end: a firing cycle (outcome Fire, from Idle only), or the
// wings and the head back at rest and the state it came from. A moving
// gesture stops at once if the turret is no longer upright.
class GestureState : public BaseState {
public:
  // Before GoToState(StateId::Gesture) (StateMachine::PlayGesture).
  void Prepare(const logic::Gesture *gesture, StateId after) {
    pending = gesture;
    returnTo = after;
  }
  void OnActivate() override;
  void OnDeactivate() override;
  void Update(ulong deltaTime) override;

private:
  void Perform(const logic::GestureStep &step, uint32_t now);
  void Finish(logic::GestureOutcome outcome, uint32_t now);

  const logic::Gesture *pending = nullptr;
  const logic::Gesture *gesture = nullptr;
  StateId returnTo = StateId::Idle;
  logic::GesturePlayer player;
  bool moves = false;
  bool headMoved = false;
  bool finished = false;
};
