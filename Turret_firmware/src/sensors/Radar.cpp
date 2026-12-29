#include "board/Log.h"
#include "Radar.h"
#include "pins.h"

#include <driver/uart.h>

namespace {
// No complete frame for this long: the targets in memory are stale (radar
// unplugged or hung). The LD2450 (and the RD-03D) send about 10 frames per second.
const ulong STALE_MS = 1000;
const ulong SIMULATED_PERIOD_MS = 100; // the radar's own rate
const ulong RAW_DUMP_MS = 5000;        // a raw dump stops by itself
const ulong RAW_LINE_MAX_MS = 200;     // a partial line is flushed after this
} // namespace

void Radar::Initialize() {
  Serial1.begin(256000, SERIAL_8N1, PIN_RADAR_RX, PIN_RADAR_TX);
  running = true;
  txConnected = true;
  startedAt = millis();
}

void Radar::End() {
  if (!running) {
    return;
  }
  Serial1.end();
  pinMode(PIN_RADAR_TX, INPUT);
  running = false;
  txConnected = false;
  parser.Reset();
  ClearTargets();
}

bool Radar::Send(const uint8_t *data, size_t length) {
  if (!running || !txConnected || Serial1.availableForWrite() < (int)length) {
    return false;
  }
  return Serial1.write(data, length) == length;
}

void Radar::ConnectTx(bool connected) {
  if (!running || connected == txConnected) {
    return;
  }
  if (connected) {
    uart_set_pin(UART_NUM_1, PIN_RADAR_TX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
  } else {
    pinMode(PIN_RADAR_TX, INPUT);
  }
  txConnected = connected;
}

void Radar::ClearTargets() {
  for (uint8_t i = 0; i < TRACK_COUNT; i++) {
    targets[i].available = false;
  }
  targetCount = 0;
}

void Radar::Update(ulong deltaTime) {
  ulong now = millis();
  if (running) {
    while (Serial1.available()) {
      uint8_t byte = (uint8_t)Serial1.read();
      bytes++;
      if (rawDump) {
        RawByte(byte, now);
      }
      // A simulation takes the place of the real frames (still counted).
      if (parser.Feed(byte) && !simulated) {
        TakeFrame(parser.Frame());
      }
    }
  }
  if (rawDump) {
    if ((long)(now - rawUntil) >= 0) {
      SetRawDump(false);
    } else if (rawCount > 0 && now - rawLineStartedAt >= RAW_LINE_MAX_MS) {
      FlushRaw();
    }
  }
  if (simulated && now - lastSimulatedAt >= SIMULATED_PERIOD_MS) {
    lastSimulatedAt = now;
    logic::RadarFrame frame = {};
    frame.target[0].present = true;
    frame.target[0].x = simX;
    frame.target[0].y = simY;
    frame.target[0].speed = simSpeed;
    simulatedFrames++;
    TakeFrame(frame);
  }
  // A1: a silent radar must not keep its last target alive forever.
  if (targetCount > 0 && now - lastFrameAt > STALE_MS) {
    ClearTargets();
    Log.println("Radar: no frame for 1 s, targets cleared");
  }
}

void Radar::TakeFrame(const logic::RadarFrame &frame) {
  uint8_t previousCount = targetCount;
  targetCount = 0;
  for (uint8_t i = 0; i < TRACK_COUNT; i++) {
    const logic::RadarFrameTarget &in = frame.target[i];
    RadarTarget &out = targets[i];
    out.available = in.present;
    if (!in.present) {
      continue;
    }
    out.previousX = out.x;
    out.previousY = out.y;
    out.x = in.x;
    out.y = in.y;
    out.speed = in.speed;
    out.resolution = in.resolution;
    targetCount++;
  }
  lastFrameAt = millis();
  if (targetCount != previousCount) {
    Log.printf("Radar: %u target(s)%s\n", targetCount, simulated ? " (simulated)" : "");
  }
}

// ------------------------------------------------------------------ simulation and raw dump

void Radar::SetSimulation(int16_t x, int16_t y, int16_t speedCms) {
  simulated = true;
  simX = x;
  simY = y;
  simSpeed = speedCms;
  lastSimulatedAt = 0; // first simulated frame at the next Update()
  Log.printf("Radar: simulated target at x %d mm, y %d mm, %d cm/s\n", x, y, speedCms);
}

void Radar::ClearSimulation() {
  if (!simulated) {
    return;
  }
  simulated = false;
  ClearTargets();
  Log.println("Radar: simulation off");
}

void Radar::SetRawDump(bool on) {
  if (on) {
    rawDump = true;
    rawUntil = millis() + RAW_DUMP_MS;
    rawCount = 0;
    Log.println("Radar: raw dump for 5 s (hexadecimal, 32 bytes per line)");
    return;
  }
  if (rawDump) {
    FlushRaw();
    rawDump = false;
    Log.println("Radar: raw dump off");
  }
}

void Radar::RawByte(uint8_t byte, ulong now) {
  if (rawCount == 0) {
    rawLineStartedAt = now;
  }
  rawLine[rawCount++] = byte;
  if (rawCount >= RAW_LINE) {
    FlushRaw();
  }
}

void Radar::FlushRaw() {
  if (rawCount == 0) {
    return;
  }
  char text[RAW_LINE * 3 + 1];
  size_t length = 0;
  for (uint8_t i = 0; i < rawCount; i++) {
    length += snprintf(text + length, sizeof(text) - length, "%02X ", rawLine[i]);
  }
  Log.printf("radar raw: %s\n", text);
  rawCount = 0;
}

// ------------------------------------------------------------------ zone

void Radar::ApplySettings(const Settings &settings) {
  zoneMaxMm = settings.GetInt(SettingId::DetectMaxMm);
  zoneHalfAngleDeg = settings.GetInt(SettingId::DetectAngle);
  zoneMaxSpeedCms = settings.GetInt(SettingId::MaxSpeedCms);
}

bool Radar::IsInZone(const RadarTarget &target) const {
  return target.available && logic::IsInZone(target.x, target.y, zoneMaxMm, zoneHalfAngleDeg) &&
         logic::IsPlausibleSpeed(target.speed, zoneMaxSpeedCms);
}

int8_t Radar::FirstTargetInZone() const {
  if (!IsAlive(STALE_MS)) {
    return -1;
  }
  for (uint8_t i = 0; i < TRACK_COUNT; i++) {
    if (IsInZone(targets[i])) {
      return i;
    }
  }
  return -1;
}

const RadarTarget &Radar::GetTarget(uint8_t index) const {
  return targets[index % TRACK_COUNT];
}

bool Radar::IsAlive(ulong maxAgeMs) const {
  return HasSeenFrame() && millis() - lastFrameAt < maxAgeMs;
}
