#pragma once

#include "Arduino.h"
#include "logic/RadarLogic.h"
#include "settings/Settings.h"

#define TRACK_COUNT logic::RADAR_TARGETS

struct RadarTarget {
  int16_t x;
  int16_t y;
  int16_t previousX;
  int16_t previousY;
  int16_t speed;
  uint16_t resolution;
  bool available;
};

// HLK-LD2450 / Ai-Thinker RD-03D on UART1: frames decoded by
// logic::RadarParser (fixed length, tested natively), targets kept here.
class Radar {
public:
  // UART1 started (boot step 7, after the radar rail on the v2).
  void Initialize();
  // UART1 stopped and its TX line back to an input, before the radar rail is
  // switched off (v2: a TX line left high feeds the unpowered radar).
  void End();
  bool IsRunning() const { return running; }
  // The TX line (J5 pin 2) carries nothing for the radar: light/EyeLink sends
  // its frames there. Send() never waits: false if there is no room, or if the
  // UART or the line is off. ConnectTx(false) turns the pin into an input
  // (unpowered eye), the reception goes on.
  bool Send(const uint8_t *data, size_t length);
  void ConnectTx(bool connected);
  // millis() of the last Initialize(): the radar needs time to send frames.
  ulong GetStartedAt() const { return startedAt; }
  void Update(ulong deltaTime);
  const RadarTarget &GetTarget(uint8_t index) const;
  uint8_t GetTargetCount() const { return targetCount; }
  // True if a complete frame arrived less than maxAgeMs ago (boot step 7).
  bool IsAlive(ulong maxAgeMs) const;
  bool HasSeenFrame() const { return GetFrameCount() > 0; }
  // Diagnostics (fault 4): bytes received, whole frames, frames dropped on a
  // bad footer. Bytes without frames = wrong baud rate or wrong protocol.
  uint32_t GetByteCount() const { return bytes; }
  uint32_t GetFrameCount() const { return parser.Frames() + simulatedFrames; }
  uint32_t GetBadFrameCount() const { return parser.BadFrames(); }
  // Detection zone (A2): DetectMaxMm, DetectAngle and MaxSpeedCms (B10: a
  // target faster than this is a reflection or a fan, 0 = no limit). Read at
  // boot and after every setting change.
  void ApplySettings(const Settings &settings);
  // In front of the radar, closer than the distance, within +-the half angle,
  // not faster than the speed limit. x / y in mm, y = distance ahead.
  bool IsInZone(const RadarTarget &target) const;
  // Index of the first live target in the zone, -1 if none or if the radar is silent.
  int8_t FirstTargetInZone() const;

  // Simulated target ("radar sim"): one target at x / y (mm) with this radial
  // speed, delivered as a frame ten times per second while the real bytes are
  // still counted but ignored. Lets the whole firing cycle run on a bench
  // without a radar (or with a silent one, fault 4).
  void SetSimulation(int16_t x, int16_t y, int16_t speedCms);
  void ClearSimulation();
  bool IsSimulated() const { return simulated; }
  // Raw dump ("radar raw"): every byte received goes to the log in
  // hexadecimal, 32 per line, for a few seconds; tells a wrong baud rate from
  // a dead line (fault 4 diagnosis).
  void SetRawDump(bool on);
  bool IsRawDumping() const { return rawDump; }

private:
  void TakeFrame(const logic::RadarFrame &frame);
  void ClearTargets();
  void RawByte(uint8_t byte, ulong now);
  void FlushRaw();

  logic::RadarParser parser;
  RadarTarget targets[TRACK_COUNT] = {};
  uint8_t targetCount = 0;
  uint32_t bytes = 0;
  int32_t zoneMaxMm = 3000;
  int32_t zoneHalfAngleDeg = 45;
  int32_t zoneMaxSpeedCms = 0;
  ulong lastFrameAt = 0;
  bool running = false;
  bool txConnected = false;
  ulong startedAt = 0;

  bool simulated = false;
  int16_t simX = 0;
  int16_t simY = 0;
  int16_t simSpeed = 0;
  ulong lastSimulatedAt = 0;
  uint32_t simulatedFrames = 0;

  static const uint8_t RAW_LINE = 32;
  bool rawDump = false;
  ulong rawUntil = 0;
  ulong rawLineStartedAt = 0;
  uint8_t rawLine[RAW_LINE] = {};
  uint8_t rawCount = 0;
};
