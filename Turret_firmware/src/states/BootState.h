#pragma once

#include "BaseState.h"
#include "logic/StateLogic.h"

// Last part of the boot sequence (docs/firmware-plan.md §3.2, steps 11 to 13):
// servos attached one at a time (Gantry attach schedule), homing, then Idle.
// setup() has already done steps 1 to 10. PWR_FLT low at any point stops the
// sequence (Fault state). Decisions: logic::BootSequence (tested natively).
class BootState : public BaseState {
public:
  void OnActivate() override;
  void Update(ulong deltaTime) override;

private:
  void Finish();

  logic::BootSequence sequence;
};
