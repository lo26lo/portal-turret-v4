#pragma once

#include "BaseState.h"

// At rest: after CooldownMs, the first live target inside the detection zone
// starts a cycle (Activate), unless the turret is not upright or the cycle
// limiter (MaxCycles10Min) says it has fired enough lately.
class IdleState : public BaseState {
public:
  void OnActivate() override;
  void Update(ulong deltaTime) override;

private:
  ulong enteredAt = 0;        // start of the CooldownMs rest
  bool restingLogged = false; // the limiter's message, once per rest
};
