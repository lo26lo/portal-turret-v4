#include "Stats.h"

#include "board/Log.h"
#include "logic/CycleLogic.h"
#include "web/Station.h"
#include <LittleFS.h>

namespace {
const char *NVS_NAMESPACE = "stats";
const char *KEY_BOOTS = "boots";
const char *KEY_CYCLES = "cycles";
const char *KEY_SERVO_MOVES = "servoMoves"; // 6 x uint32 (blob)
const char *KEY_SERVO_MS = "servoMs";
const char *KEY_DARTS = "darts"; // loaded mask (logic::DartBit)
const char *KEY_DARTS_FIRED = "dartsFired";
const uint32_t SERVO_SAVE_PERIOD_MS = 10 * 60 * 1000;
// The file starts again from scratch past this size (about 600 cycles): the
// web page and the PC client only ever need the recent ones.
const size_t HISTORY_MAX_BYTES = 32 * 1024;
const char *HISTORY_HEADER = "time,uptime_s,x_mm,y_mm,distance_mm,angle_deg\n";
} // namespace

const char *Stats::HISTORY_FILE = "/history.csv";

void Stats::Begin() {
  ready = prefs.begin(NVS_NAMESPACE, false);
  if (!ready) {
    return;
  }
  boots = prefs.getUInt(KEY_BOOTS, 0) + 1;
  totalCycles = prefs.getUInt(KEY_CYCLES, 0);
  prefs.putUInt(KEY_BOOTS, boots);
  prefs.getBytes(KEY_SERVO_MOVES, servoMoves, sizeof(servoMoves));
  prefs.getBytes(KEY_SERVO_MS, servoAttachedMs, sizeof(servoAttachedMs));
  dartsLoaded = prefs.getUChar(KEY_DARTS, 0);
  dartsFired = prefs.getUInt(KEY_DARTS_FIRED, 0);
}

// One write per shot or reload: a few a day at most.
void Stats::FireDarts(uint8_t mask) {
  uint8_t was = dartsLoaded;
  dartsLoaded &= ~mask;
  for (uint8_t bits = was & mask; bits; bits &= bits - 1) {
    dartsFired++;
  }
  if (ready) {
    prefs.putUChar(KEY_DARTS, dartsLoaded);
    prefs.putUInt(KEY_DARTS_FIRED, dartsFired);
  }
}

void Stats::LoadDarts(uint8_t mask) {
  dartsLoaded |= mask;
  if (ready) {
    prefs.putUChar(KEY_DARTS, dartsLoaded);
  }
}

void Stats::AddServoUse(uint8_t channel, uint32_t moves, uint32_t attachedMs, uint32_t now) {
  if (channel < SERVO_COUNT && (moves != 0 || attachedMs != 0)) {
    servoMoves[channel] += moves;
    servoAttachedMs[channel] += attachedMs;
    servoDirty = true;
  }
  if (servoDirty && now - servoSavedAt >= SERVO_SAVE_PERIOD_MS) {
    Flush();
    servoSavedAt = now;
  }
}

void Stats::Flush() {
  if (!ready || !servoDirty) {
    return;
  }
  prefs.putBytes(KEY_SERVO_MOVES, servoMoves, sizeof(servoMoves));
  prefs.putBytes(KEY_SERVO_MS, servoAttachedMs, sizeof(servoAttachedMs));
  servoDirty = false;
}

void Stats::CountCycle(int16_t x, int16_t y) {
  sessionCycles++;
  totalCycles++;
  lastCycleAt = millis();
  // One write per cycle: a cycle lasts several seconds, well within what
  // the wear levelling of NVS can take.
  if (ready) {
    prefs.putUInt(KEY_CYCLES, totalCycles);
  }
  CycleRecord record = {(uint32_t)lastCycleAt, x, y};
  recent[recentHead] = record;
  recentHead = (recentHead + 1) % HISTORY_RAM;
  if (recentCount < HISTORY_RAM) {
    recentCount++;
  }
  AppendHistory(record);
}

// One line of CSV per cycle. LittleFS not mounted (fault 6): nothing written.
void Stats::AppendHistory(const CycleRecord &record) {
  size_t size = HistorySize();
  if (size > HISTORY_MAX_BYTES) {
    LittleFS.remove(HISTORY_FILE);
    size = 0;
  }
  File file = LittleFS.open(HISTORY_FILE, FILE_APPEND);
  if (!file) {
    return;
  }
  if (size == 0) {
    file.print(HISTORY_HEADER);
  }
  float distance = sqrtf((float)record.x * record.x + (float)record.y * record.y);
  float angle = logic::AimAngleDeg(record.x, record.y, 90.0f);
  String when = Station::HasTime() ? Station::LocalTime() : String("");
  file.printf("%s,%lu,%d,%d,%d,%.1f\n", when.c_str(), (unsigned long)(record.atMs / 1000), record.x, record.y,
              (int)lroundf(distance), (double)angle);
  file.close();
}

size_t Stats::HistorySize() const {
  File file = LittleFS.open(HISTORY_FILE, FILE_READ);
  if (!file) {
    return 0;
  }
  size_t size = file.size();
  file.close();
  return size;
}

void Stats::CountTarget() {
  sessionTargets++;
}

void Stats::Clear() {
  boots = totalCycles = sessionCycles = sessionTargets = 0;
  lastCycleAt = 0;
  recentHead = recentCount = 0;
  memset(servoMoves, 0, sizeof(servoMoves));
  memset(servoAttachedMs, 0, sizeof(servoAttachedMs));
  servoDirty = false;
  dartsLoaded = 0;
  dartsFired = 0;
  if (ready) {
    prefs.clear();
  }
  LittleFS.remove(HISTORY_FILE);
}

uint32_t Stats::CyclesInLast(uint32_t windowMs, uint32_t now) const {
  uint32_t count = 0;
  for (uint8_t i = 0; i < recentCount; i++) {
    const CycleRecord &record = recent[(recentHead + HISTORY_RAM - 1 - i) % HISTORY_RAM];
    // Signed: a record stamped later than `now` (same loop) counts as 0 ms ago.
    if ((int32_t)(now - record.atMs) < (int32_t)windowMs) {
      count++;
    }
  }
  return count;
}

String Stats::RecentCycles(uint8_t count) const {
  String out;
  for (uint8_t i = 0; i < recentCount && i < count; i++) {
    const CycleRecord &record = recent[(recentHead + HISTORY_RAM - 1 - i) % HISTORY_RAM];
    float distance = sqrtf((float)record.x * record.x + (float)record.y * record.y);
    out += "  " + String((millis() - record.atMs) / 1000) + " s ago: ";
    if (record.x == 0 && record.y == 0) {
      out += "demo\n";
    } else {
      out += String((int)lroundf(distance)) + " mm, " + String(logic::AimAngleDeg(record.x, record.y, 90.0f), 1) +
             " deg\n";
    }
  }
  return out;
}
