#pragma once

#include "BaseState.h"
#include "StateId.h"
#include "logic/StateLogic.h"

// Deployment: the *activate* voice line, the wings open (each stops on its
// Hall threshold), then the guns come out and the burst starts (Firing).
// The decisions are logic::ActivateSequence (tested natively); this state
// only reads the hardware and moves it. A wing that does not reach its open
// threshold (Wing::IsBlocked) ends the cycle at once through Disengage.
class ActivateState : public BaseState {
public:
  void OnActivate() override;
  void Update(ulong deltaTime) override;

private:
  logic::ActivateSequence sequence;
  bool fast = false; // FastCms: alarm line, no wait
};
