#pragma once

// Pure logic of the states (Booting, Idle, Activate, Disengage, Fault),
// without Arduino: the states in states/* only read the hardware into an
// Inputs struct, call Step(), and act on the Action returned. The sequences
// are driven step by step by the native tests (test/test_logic), which is the
// "bench" of the state machine: wing blocked, voice too long, power fault,
// limiter... all checked on the computer. Firing and Searching: CycleLogic.h.

#include <stdint.h>

namespace logic {

// ------------------------------------------------------------------ Booting

struct BootInputs {
  bool powerFault = false;    // PWR_FLT low: the sequence stops (Fault)
  bool servosAllowed = true;  // false in debug mode (one servo at a time) and reduced mode
  bool quietBoot = false;     // patrol from the deep sleep: no servo
  bool attachPending = false; // Gantry still has servos waiting for their turn
  bool homing = false;        // a wing is closing
  uint32_t now = 0;
};

enum class BootAction { Wait, Fault, StartAttach, Home, Finish };

// Steps 11 to 13: attach (rotate Z, X, guns), home the wings, done. Each
// phase has a time limit: the state never waits forever on a servo.
class BootSequence {
public:
  static const uint32_t ATTACH_TIMEOUT_MS = 10000;
  static const uint32_t HOMING_TIMEOUT_MS = 5000;
  enum class Phase : uint8_t { Start, Attach, Homing, Done };

  void Begin(uint32_t now) {
    phase = Phase::Start;
    phaseAt = now;
  }
  BootAction Step(const BootInputs &in) {
    if (in.powerFault) {
      return BootAction::Fault;
    }
    switch (phase) {
    case Phase::Start:
      if (!in.servosAllowed || in.quietBoot) {
        phase = Phase::Done;
        return BootAction::Finish;
      }
      phase = Phase::Attach;
      phaseAt = in.now;
      return BootAction::StartAttach;
    case Phase::Attach:
      if (in.attachPending && in.now - phaseAt < ATTACH_TIMEOUT_MS) {
        return BootAction::Wait;
      }
      phase = Phase::Homing;
      phaseAt = in.now;
      return BootAction::Home;
    case Phase::Homing:
      if ((in.homing || in.attachPending) && in.now - phaseAt < HOMING_TIMEOUT_MS) {
        return BootAction::Wait;
      }
      phase = Phase::Done;
      return BootAction::Finish;
    default: return BootAction::Wait;
    }
  }
  Phase GetPhase() const { return phase; }

private:
  Phase phase = Phase::Start;
  uint32_t phaseAt = 0;
};

// ------------------------------------------------------------------ Idle

struct IdleInputs {
  bool canDeploy = true;      // turret upright (or not checkable)
  bool targetInZone = false;  // a live target inside the detection zone
  uint32_t cooldownMs = 5000; // CooldownMs
  int32_t maxCycles = 0;      // MaxCycles10Min, 0 = no limit
  uint32_t recentCycles = 0;  // cycles started in the last ten minutes
  uint32_t now = 0;
};

enum class IdleAction { Wait, Resting, Fire };

// Fire on a target once the rest is over, unless the limiter says enough.
inline IdleAction IdleDecision(uint32_t enteredAt, const IdleInputs &in) {
  if (!in.canDeploy || in.now - enteredAt < in.cooldownMs || !in.targetInZone) {
    return IdleAction::Wait;
  }
  if (in.maxCycles > 0 && in.recentCycles >= (uint32_t)in.maxCycles) {
    return IdleAction::Resting;
  }
  return IdleAction::Fire;
}

// ------------------------------------------------------------------ Activate

struct ActivateInputs {
  bool wingsOpen = false;    // both wings at their open threshold
  bool wingBlocked = false;  // a wing timed out short of its threshold
  bool voicePlaying = false; // the *activate* line still plays
  uint32_t now = 0;
};

enum class ActivateAction { Wait, ExtendGuns, StartFiring, Retire };

// Wings open (time limit), guns out, half a second, the voice line ends (or
// 3.5 s from the start), then Firing. A blocked wing retires at once.
class ActivateSequence {
public:
  static const uint32_t WINGS_OPEN_TIMEOUT_MS = 6000;
  static const uint32_t GUNS_OUT_MS = 500;
  static const uint32_t VOICE_WAIT_MAX_MS = 3500;
  enum class Phase : uint8_t { Opening, GunsOut, Voice, Done };

  void Begin(uint32_t now) {
    phase = Phase::Opening;
    startedAt = phaseAt = now;
  }
  ActivateAction Step(const ActivateInputs &in) {
    switch (phase) {
    case Phase::Opening:
      if (in.wingBlocked || (!in.wingsOpen && in.now - phaseAt >= WINGS_OPEN_TIMEOUT_MS)) {
        phase = Phase::Done;
        return ActivateAction::Retire;
      }
      if (!in.wingsOpen) {
        return ActivateAction::Wait;
      }
      phase = Phase::GunsOut;
      phaseAt = in.now;
      return ActivateAction::ExtendGuns;
    case Phase::GunsOut:
      if (in.now - phaseAt < GUNS_OUT_MS) {
        return ActivateAction::Wait;
      }
      phase = Phase::Voice;
      return ActivateAction::Wait;
    case Phase::Voice:
      if (in.voicePlaying && in.now - startedAt < VOICE_WAIT_MAX_MS) {
        return ActivateAction::Wait;
      }
      phase = Phase::Done;
      return ActivateAction::StartFiring;
    default: return ActivateAction::Wait;
    }
  }
  Phase GetPhase() const { return phase; }

private:
  Phase phase = Phase::Opening;
  uint32_t startedAt = 0;
  uint32_t phaseAt = 0;
};

// ------------------------------------------------------------------ Disengage

struct DisengageInputs {
  bool wingsClosing = false; // a wing still moving towards closed
  uint32_t now = 0;
};

enum class DisengageAction { Wait, CloseWings, Done };

// Guns in (already commanded by the state), half a second, wings closed
// (time limit), half a second, done.
class DisengageSequence {
public:
  static const uint32_t GUNS_IN_MS = 500;
  static const uint32_t SETTLE_MS = 500;
  static const uint32_t CLOSE_TIMEOUT_MS = 6000;
  enum class Phase : uint8_t { GunsIn, Closing, Settle, Done };

  void Begin(uint32_t now) {
    phase = Phase::GunsIn;
    phaseAt = now;
  }
  DisengageAction Step(const DisengageInputs &in) {
    switch (phase) {
    case Phase::GunsIn:
      if (in.now - phaseAt < GUNS_IN_MS) {
        return DisengageAction::Wait;
      }
      phase = Phase::Closing;
      phaseAt = in.now;
      return DisengageAction::CloseWings;
    case Phase::Closing:
      if (in.wingsClosing && in.now - phaseAt < CLOSE_TIMEOUT_MS) {
        return DisengageAction::Wait;
      }
      phase = Phase::Settle;
      phaseAt = in.now;
      return DisengageAction::Wait;
    case Phase::Settle:
      if (in.now - phaseAt < SETTLE_MS) {
        return DisengageAction::Wait;
      }
      phase = Phase::Done;
      return DisengageAction::Done;
    default: return DisengageAction::Wait;
    }
  }
  Phase GetPhase() const { return phase; }

private:
  Phase phase = Phase::GunsIn;
  uint32_t phaseAt = 0;
};

// ------------------------------------------------------------------ Fault

// Power fault: the load is shed on entry; the turret resumes (Booting) once
// PWR_FLT has stayed high for RECOVERY_MS.
class FaultRecovery {
public:
  static const uint32_t RECOVERY_MS = 2000;

  void Begin() { high = false; }
  // True once PWR_FLT has been high for RECOVERY_MS without a dip.
  bool Step(bool powerFault, uint32_t now) {
    if (powerFault) {
      high = false;
      return false;
    }
    if (!high) {
      high = true;
      highSince = now;
      return false;
    }
    return now - highSince >= RECOVERY_MS;
  }

private:
  bool high = false;
  uint32_t highSince = 0;
};

} // namespace logic
