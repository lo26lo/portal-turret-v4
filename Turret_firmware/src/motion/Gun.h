#pragma once

#include "Arduino.h"
#include "ServoChannel.h"
#include "settings/Settings.h"

// The gun of a wing. GunType "barrels" (upstream): the servo slides the barrels
// out and in. GunType "darts" (canonlolo3): a cam on the servo releases the top
// or bottom latch and the spring throws the dart; Extend / Retract then only
// put the cam at its neutral (sliding to 160 deg would push the latches past
// their travel).
class Gun {
public:
  Gun(int servoPin);
  // GunType, GunNeutral, GunTop/Bottom/BothDeg, GunFireMs (settings may be
  // nullptr before Wing::Initialize: barrels).
  void ApplySettings(Settings *settings, bool leftWing);
  void Extend();
  void Retract();
  enum class Shot : uint8_t { Top, Bottom, Both };
  // Darts only (false otherwise): cam to the angle of `shot`, held GunFireMs
  // once the pulse is there, then back to neutral.
  bool Fire(Shot shot);
  bool IsFiring() const { return fireState != FireState::Off; }
  bool HasDarts() const { return darts; }
  // D6: detached ~500 ms after the last command (nothing loads the gun).
  void Update(ulong now);
  void Detach();
  ServoChannel &GetChannel() { return channel; }

private:
  enum class FireState : uint8_t { Off, Moving, Holding };

  int servoPin;
  ServoChannel channel;
  Settings *settings = nullptr;
  bool left = true;
  bool darts = false;
  FireState fireState = FireState::Off;
  ulong holdingSince = 0;
};
