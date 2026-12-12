#pragma once

// Pure servo logic, without Arduino: used by motion/ServoChannel and the
// native tests (test/test_logic).

#include <stdint.h>

namespace logic {

// Speed ramp of a positional servo (setting ServoRamp): the pulse moves from
// current towards target by at most usPerSecond x elapsed, and at least 1 us
// per call while it is not there, so that a slow ramp always ends.
// usPerSecond <= 0: no ramp, straight to the target.
inline int RampStep(int current, int target, int32_t usPerSecond, uint32_t elapsedMs) {
  if (usPerSecond <= 0 || current == target) {
    return target;
  }
  int64_t step = (int64_t)usPerSecond * elapsedMs / 1000;
  if (step < 1) {
    step = 1;
  }
  int64_t distance = (int64_t)target - current;
  if (distance > step) {
    return current + (int)step;
  }
  if (distance < -step) {
    return current - (int)step;
  }
  return target;
}

// Dart cannon (setting GunType = darts): the servo angle for a cam angle given
// for the left wing (settings GunTopDeg...), the right wing turning the other
// way. The cam angle is bounded to +-DART_CAM_MAX_DEG (beyond, the cam pushes
// the latches past their travel) and the result to 0..180.
const int DART_CAM_MAX_DEG = 24;

inline int DartServoAngle(int neutralDeg, int camDeg, bool leftWing) {
  if (camDeg > DART_CAM_MAX_DEG) {
    camDeg = DART_CAM_MAX_DEG;
  } else if (camDeg < -DART_CAM_MAX_DEG) {
    camDeg = -DART_CAM_MAX_DEG;
  }
  int angle = leftWing ? neutralDeg + camDeg : neutralDeg - camDeg;
  return angle < 0 ? 0 : angle > 180 ? 180 : angle;
}

// The four darts as bits of a mask (loaded / fired), in this order.
enum DartBit : uint8_t { DartLeftTop = 1, DartLeftBottom = 2, DartRightTop = 4, DartRightBottom = 8 };
const uint8_t DARTS_ALL = 0x0F;

// The darts that "fire <top|bottom|both> [left|right|both]" releases.
inline uint8_t DartMask(bool top, bool bottom, bool left, bool right) {
  uint8_t mask = 0;
  if (left) {
    mask |= (top ? DartLeftTop : 0) | (bottom ? DartLeftBottom : 0);
  }
  if (right) {
    mask |= (top ? DartRightTop : 0) | (bottom ? DartRightBottom : 0);
  }
  return mask;
}

} // namespace logic
