#include "board/Log.h"
#include "board/Power.h"
#include "Wing.h"
#include "Arduino.h"
#include "logic/HallLogic.h"
#include "pins.h"

// Continuous rotation servos stop at 1500 us + trim (WingTrimL / WingTrimR).
#define STOP_US 1500
// Speed offset from the stop point. The V4 used write(90 +- 45) with a
// 500-2400 us range, i.e. +-475 us around 1450 us.
#define SPEED_US 475
#define MOVE_TIMEOUT_MS 2000
// Hall sensor diagnostics (plan §7 lot 8).
#define HALL_RAIL_MS 1000  // at a rail for this long = unplugged or shorted
#define HALL_MIN_SWING 150 // less change than this during a movement = stuck

Wing::Wing(int servoPinIn, int gunServoPinIn, int hallSensorPinIn)
    : servoPin(servoPinIn), hallSensorPin(hallSensorPinIn),
      channel(servoPinIn, servoPinIn == PIN_WING_LEFT ? "wing left" : "wing right"), gun(gunServoPinIn) {}

void Wing::Initialize(Settings &settingsIn, bool leftIn) {
  settings = &settingsIn;
  left = leftIn;
  ApplySettings();
  // A reset in the middle of a cycle can leave the wing open: do not assume closed.
  isOpen = ReadPosition() == WingPosition::Open;
}

void Wing::ApplySettings() {
  if (settings == nullptr) {
    return;
  }
  hallOpen = settings->GetInt(left ? SettingId::HallOpenL : SettingId::HallOpenR);
  hallClosed = settings->GetInt(left ? SettingId::HallCloseL : SettingId::HallCloseR);
  trimUs = settings->GetInt(left ? SettingId::WingTrimL : SettingId::WingTrimR);
  gun.ApplySettings(settings, left);
}

// Polarity handled in logic/HallLogic.h (tested natively).
bool Wing::IsPastOpen(uint16_t value) const {
  return logic::HallPastOpen(value, hallOpen, hallClosed);
}

bool Wing::IsPastClosed(uint16_t value) const {
  return logic::HallPastClosed(value, hallOpen, hallClosed);
}

uint8_t Wing::GetOpenPercent() const {
  // A faulty sensor says nothing: fall back on the known end state.
  if (hallFault) {
    return isOpen ? 100 : 0;
  }
  return logic::HallPercent(lastHall, hallOpen, hallClosed);
}

uint16_t Wing::ReadHall() {
  lastHall = analogRead(hallSensorPin);
  return lastHall;
}

WingPosition Wing::ReadPosition() {
  uint16_t hallValue = ReadHall();
  if (IsPastOpen(hallValue)) {
    return WingPosition::Open;
  }
  if (IsPastClosed(hallValue)) {
    return WingPosition::Closed;
  }
  return WingPosition::Unknown;
}

void Wing::Detach() {
  channel.Release("wing detach");
  gun.Detach();
  partTarget = NO_PART;
  isOpening = false;
  isClosing = false;
}

void Wing::Stop() {
  // D6: no pulse = the continuous servo stops dead, no creeping from a bad neutral.
  channel.Release("wing stop");
}

void Wing::Open() {
  if (isOpen) {
    return;
  }
  Log.println("Opening Wing");
  Power::On(Rail::Hall); // v2, HallPower "while a wing moves": the move stops on the sensor
  partTarget = NO_PART;
  isOpening = true;
  isClosing = false;
  blocked = false;
  timeMoving = 0;
  moveMin = 4095;
  moveMax = 0;
  channel.SetMicroseconds(STOP_US + trimUs + (left ? SPEED_US : -SPEED_US));
}

void Wing::Close() {
  if (!isOpen) {
    return;
  }
  StartClosing();
}

void Wing::Home() {
  Power::On(Rail::Hall);
  if (ReadPosition() == WingPosition::Closed) {
    isOpen = false;
    return;
  }
  Log.println("Homing Wing");
  StartClosing();
}

bool Wing::MoveTo(uint8_t percent) {
  if (percent >= 100) {
    Open();
    return true;
  }
  if (percent == 0) {
    Home();
    return true;
  }
  if (hallFault || hallOpen == hallClosed) {
    return false;
  }
  Power::On(Rail::Hall);
  uint8_t now = logic::HallPercent(ReadHall(), hallOpen, hallClosed);
  if (abs((int)now - (int)percent) < 5) {
    return true;
  }
  bool towardsOpen = percent > now;
  Log.printf("Wing %s to %u %%\n", left ? "left" : "right", percent);
  partTarget = percent;
  isOpening = towardsOpen;
  isClosing = !towardsOpen;
  isOpen = false;
  blocked = false;
  timeMoving = 0;
  moveMin = 4095;
  moveMax = 0;
  channel.SetMicroseconds(STOP_US + trimUs + ((left == towardsOpen) ? SPEED_US : -SPEED_US));
  return true;
}

void Wing::StartClosing() {
  Log.println("Closing Wing");
  Power::On(Rail::Hall);
  partTarget = NO_PART;
  isOpening = false;
  isClosing = true;
  isOpen = false;
  blocked = false;
  timeMoving = 0;
  moveMin = 4095;
  moveMax = 0;
  channel.SetMicroseconds(STOP_US + trimUs + (left ? -SPEED_US : SPEED_US));
}

void Wing::TestStop(int32_t trim, ulong ms) {
  isOpening = false;
  isClosing = false;
  trimUs = constrain(trim, -200, 200);
  channel.SetMicroseconds(STOP_US + trimUs);
  stopTest = true;
  stopTestUntil = millis() + ms;
}

void Wing::Jog(bool towardsOpen) {
  Power::On(Rail::Hall);
  isOpening = false;
  isClosing = false;
  stopTest = false;
  blocked = false;
  channel.SetMicroseconds(STOP_US + trimUs + ((left == towardsOpen) ? SPEED_US : -SPEED_US));
}

void Wing::StopJog(bool atOpen) {
  channel.Release("jog stop");
  isOpen = atOpen;
}

Gun &Wing::GetGun() {
  return gun;
}

void Wing::Update(ulong deltaTime) {
  uint16_t hallValue = ReadHall();
  gun.Update(millis());

  // Rail check at all times, while the sensors are powered (v2: 3V3_HALL may
  // be off, the 100k pull-downs then read 0).
  if (!Power::IsOn(Rail::Hall)) {
    railTime = 0;
  } else if (logic::HallAtRail(hallValue)) {
    railTime += deltaTime;
    if (railTime >= HALL_RAIL_MS && !hallFault) {
      hallFault = true;
      Log.printf("Wing %s: Hall sensor at a rail (%u)\n", left ? "left" : "right", hallValue);
    }
  } else {
    railTime = 0;
  }

  if (stopTest && (long)(millis() - stopTestUntil) >= 0) {
    stopTest = false;
    Stop();
  }

  if (!isOpening && !isClosing) {
    return;
  }
  // The timeout only runs once the servo is actually attached (it may wait
  // for its turn in the attach schedule).
  if (!channel.IsAttached()) {
    return;
  }

  moveMin = min(moveMin, hallValue);
  moveMax = max(moveMax, hallValue);
  timeMoving += deltaTime;

  // MoveTo: stop at the partial position (the end thresholds below still apply).
  if (partTarget != NO_PART) {
    uint8_t at = logic::HallPercent(hallValue, hallOpen, hallClosed);
    if ((isOpening && at >= partTarget) || (isClosing && at <= partTarget)) {
      Log.printf("Wing %s at %u %%\n", left ? "left" : "right", at);
      partTarget = NO_PART;
      lastTimedOut = false;
      isOpening = false;
      isClosing = false;
      Stop();
      return;
    }
  }

  if (isOpening && IsPastOpen(hallValue)) {
    Log.println("Wing Is Open");
    lastTimedOut = false;
    isOpening = false;
    isOpen = true;
    hallFault = false;
    Stop();
    return;
  }

  if (isClosing && IsPastClosed(hallValue)) {
    Log.println("Wing Is Closed");
    lastTimedOut = false;
    isClosing = false;
    hallFault = false;
    Stop();
    return;
  }

  if (timeMoving >= MOVE_TIMEOUT_MS) {
    const char *side = left ? "left" : "right";
    lastTimedOut = true;
    if (moveMax - moveMin < HALL_MIN_SWING) {
      hallFault = true;
      Log.printf("Wing %s: Hall sensor did not change during the movement (%u..%u)\n", side, moveMin, moveMax);
    }
    if (partTarget != NO_PART) {
      // A partial move (mood gesture) that did not get there: not open, not blocked
      // (that would end the next firing cycle at once).
      partTarget = NO_PART;
      isOpen = false;
      Log.printf("Wing %s: timeout on a partial move\n", side);
    } else if (isOpening) {
      // A broken sensor cannot say where the wing is: assume it got there, so
      // that a sensor failure does not keep the turret closed. A healthy sensor
      // that never saw the open threshold means the wing is stuck (or the
      // thresholds are wrong): not open, the cycle retires.
      isOpen = hallFault;
      blocked = !hallFault;
      Log.printf("Wing %s: timeout while opening, %s\n", side,
                 hallFault ? "Hall sensor faulty: assumed open"
                           : "not at the open threshold: blocked (or Hall thresholds to calibrate)");
    } else {
      Log.printf("Wing %s: timeout while closing\n", side);
    }
    isOpening = false;
    isClosing = false;
    Stop();
  }
}

bool Wing::IsOpen() {
  return isOpen;
}
bool Wing::IsClosing() {
  return isClosing;
}
