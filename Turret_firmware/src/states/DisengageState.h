#pragma once

#include "BaseState.h"
#include "StateId.h"
#include "logic/StateLogic.h"

// End of a cycle: the *retire* voice line, guns in, rotations centred, wings
// closed (each stops on its Hall threshold or its 2 s timeout), then Idle (or
// Manual in debug mode). Decisions: logic::DisengageSequence (tested natively).
class DisengageState : public BaseState {
public:
  void OnActivate() override;
  void Update(ulong deltaTime) override;

private:
  logic::DisengageSequence sequence;
};
