#pragma once

// Pure logic of the link to the AMOLED eye (light/EyeLink), without Arduino:
// used by the firmware and by the native tests (test/test_logic).
//
// The eye is a second board (Waveshare ESP32-S3-Touch-AMOLED-1.32) that takes
// the place of the LED ring. Its "radar" input reads LD2450 frames, so the
// turret speaks that format to it: the frame of logic::RadarParser, with one
// target, the one the turret itself reacts to, or none.

#include <stdint.h>
#include <string.h>

#include "logic/RadarLogic.h"

namespace logic {

const uint8_t EYE_FRAME_LENGTH = 4 + RadarParser::PAYLOAD + 2; // 30

// Without a new radar frame (silent radar), a frame still leaves this often.
const uint32_t EYE_REPEAT_MS = 200;

// "The turret makes noise": the eye has a microphone and must not take the
// turret's own voice, shots and servos for a noise in the room. Resolution of
// the third slot, otherwise empty (x and y 0): not a target for any reader.
const uint16_t EYE_NOISE_MARK = 0xB217;

// The reverse of DecodeLd2450. Magnitude on 15 bits: -32768 becomes -32767.
inline void EncodeLd2450(int16_t value, uint8_t *out) {
  int32_t magnitude = value < 0 ? -(int32_t)value : value;
  if (magnitude > 0x7FFF) {
    magnitude = 0x7FFF;
  }
  out[0] = (uint8_t)(magnitude & 0xFF);
  out[1] = (uint8_t)((magnitude >> 8) | (value >= 0 ? 0x80 : 0x00));
}

// One frame for the eye: `target` in the first slot, or nobody (nullptr);
// `noisy` sets EYE_NOISE_MARK.
inline void BuildEyeFrame(const RadarFrameTarget *target, bool noisy, uint8_t (&out)[EYE_FRAME_LENGTH]) {
  memset(out, 0, EYE_FRAME_LENGTH);
  out[0] = 0xAA;
  out[1] = 0xFF;
  out[2] = 0x03;
  if (target != nullptr) {
    EncodeLd2450(target->x, out + 4);
    EncodeLd2450(target->y, out + 6);
    EncodeLd2450(target->speed, out + 8);
    out[10] = (uint8_t)(target->resolution & 0xFF);
    out[11] = (uint8_t)(target->resolution >> 8);
  }
  if (noisy) {
    out[26] = (uint8_t)(EYE_NOISE_MARK & 0xFF);
    out[27] = (uint8_t)(EYE_NOISE_MARK >> 8);
  }
  out[EYE_FRAME_LENGTH - 2] = 0x55;
  out[EYE_FRAME_LENGTH - 1] = 0xCC;
}

// A frame follows each radar frame (about ten per second), so that the eye
// moves as soon as the target does, and a change of `noisy` at once: the eye
// stops listening before the sound comes out.
inline bool EyeFrameDue(bool newRadarFrame, bool noisyChanged, uint32_t now, uint32_t lastSentAt) {
  return newRadarFrame || noisyChanged || now - lastSentAt >= EYE_REPEAT_MS;
}

} // namespace logic
