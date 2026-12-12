#pragma once

#include <Arduino.h>
#include <Preferences.h>

// Usage counters (improvement C6): boots and firing cycles kept in NVS,
// plus what happened since this boot. Shown on the debug screen, the web
// page and with the "stats" command.
// History: every cycle is appended to /history.csv on LittleFS (clock time
// when NTP has set it, uptime, target position), served by GET /api/history
// and summarised by the "history" command; the last cycles of this session
// are also kept in RAM for the cycle limiter (MaxCycles10Min).
class Stats {
public:
  struct CycleRecord {
    uint32_t atMs; // millis() when the cycle started
    int16_t x;     // target position (mm) that started it; 0 / 0 for a demo
    int16_t y;
  };
  static const uint8_t HISTORY_RAM = 32;
  static const char *HISTORY_FILE;

  // Boot: reads the counters and counts this boot.
  void Begin();
  // A firing cycle started (state Activate entered), with the target that
  // started it (0 / 0 when none: demo cycle).
  void CountCycle(int16_t x, int16_t y);
  // A new target appeared on the radar.
  void CountTarget();
  // Factory reset: every counter back to zero (NVS and RAM), history file removed.
  void Clear();

  uint32_t GetBoots() const { return boots; }
  uint32_t GetTotalCycles() const { return totalCycles; }
  uint32_t GetSessionCycles() const { return sessionCycles; }
  uint32_t GetSessionTargets() const { return sessionTargets; }
  // millis() of the last cycle, 0 if none since boot.
  ulong GetLastCycleAt() const { return lastCycleAt; }
  // Cycles started during the last windowMs (this session).
  uint32_t CyclesInLast(uint32_t windowMs, uint32_t now) const;
  // The last `count` cycles of this session, newest first, one line each.
  String RecentCycles(uint8_t count) const;
  // Size of the history file, 0 if none.
  size_t HistorySize() const;

  // Servo wear (one entry per Gantry channel): pulses that changed the
  // position, and seconds spent attached, since the first boot. Added by
  // main every loop (AddServoUse), written to NVS every ten minutes when they
  // changed and before a restart (Flush).
  static const uint8_t SERVO_COUNT = 6;
  void AddServoUse(uint8_t channel, uint32_t moves, uint32_t attachedMs, uint32_t now);
  uint32_t GetServoMoves(uint8_t channel) const { return channel < SERVO_COUNT ? servoMoves[channel] : 0; }
  uint32_t GetServoSeconds(uint8_t channel) const {
    return channel < SERVO_COUNT ? servoAttachedMs[channel] / 1000 : 0;
  }
  void Flush();

  // Dart cannon (GunType darts): which of the four darts are loaded
  // (logic::DartBit mask), kept in NVS. No sensor: a dart counts as gone once
  // fired, and as there once "reload" says so.
  uint8_t GetDartsLoaded() const { return dartsLoaded; }
  uint32_t GetDartsFired() const { return dartsFired; }
  void FireDarts(uint8_t mask);
  void LoadDarts(uint8_t mask);

private:
  void AppendHistory(const CycleRecord &record);

  Preferences prefs;
  bool ready = false;
  uint32_t boots = 0;
  uint32_t totalCycles = 0;
  uint32_t sessionCycles = 0;
  uint32_t sessionTargets = 0;
  ulong lastCycleAt = 0;
  uint32_t servoMoves[SERVO_COUNT] = {};
  uint32_t servoAttachedMs[SERVO_COUNT] = {};
  bool servoDirty = false;
  uint8_t dartsLoaded = 0;
  uint32_t dartsFired = 0;
  uint32_t servoSavedAt = 0;
  CycleRecord recent[HISTORY_RAM] = {};
  uint8_t recentHead = 0;  // next slot to write
  uint8_t recentCount = 0; // slots in use
};
