#pragma once

#include <Arduino.h>
#include <FS.h>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <functional>

#include "Turret.h"
#include "control/CommandTable.h"
#include "logic/MenuLogic.h"
#include "logic/Personality.h"
#include "web/AccessPoint.h"
#include "web/Station.h"

class StateMachine;
class SelfTest;
class Sleep;

// Commands shared by the serial console (lot 10), the web page (lot 12) and
// the debug menu. Everything that touches hardware runs in loop(): the web
// server task only queues command lines (plan §10.2).
//
// One command = one row of commands::TABLE (control/CommandTable.h, pure data,
// tested natively): name, usage, one-line help, category, id and what it
// needs (test mode, full power). HANDLERS maps each id to a method, in the
// order of the table. "help" is generated from the table;
// scripts/check_commands.py checks that the README lists every row. Handlers
// live in files by subject: Actions.cpp (dispatch, settings, system,
// audio, network, status), ActionsHardware.cpp (servos, wings, guns, LEDs,
// calibration), ActionsLab.cpp (pins, rails, sweeps, load test),
// ActionsPersonality.cpp (optional decorative mode).
class Actions {
public:
  typedef String (Actions::*Handler)(const String &args);
  static const Handler HANDLERS[(size_t)commands::Id::Count];

  void Initialize(Turret &turret, StateMachine &stateMachine, AccessPoint &accessPoint, Station &station);
  // loop(): serial console input, queued web commands, OTA shutdown, reboot.
  void Update();

  // Runs one command line in loop() context and returns the answer.
  String Execute(const String &line);
  // Web server task: queues a line for loop(). False if the queue is full.
  bool Enqueue(const String &line);

  // GET /api/status. Cached values only (runs in the web server task).
  String StatusJson();
  // GET /api/meta: the lists the page needs (fault names, IMU axes, voices,
  // servo aliases, states), in the screen language, so that they live in one
  // place (the firmware). Constant: read once by the page.
  String MetaJson() const;

  // Reads every setting again into the modules that cache them (plan §10.5).
  void ApplyAllSettings();
  // Shutdown sequence (plan §3.3): servos detached, amp shut down, I2S stopped, LEDs off.
  void ShutdownForRestart();
  // Web server task, OTA upload start: asks loop() to shut down and waits for it
  // (plan §10.5: stop before accepting the data). False on timeout.
  bool RequestOtaShutdown(uint32_t timeoutMs);
  // L5: what draws current right now (servos attached, sound, amplifier, LEDs),
  // logged with each PWR_FLT event.
  String LoadSnapshot();
  // Debug menu (ui/DebugUi): where the "key" and "screen" commands go.
  void SetDebugUi(std::function<void(logic::MenuKey)> keys, std::function<String()> screen,
                  std::function<bool()> displayPresent) {
    keyHandler = keys;
    screenText = screen;
    hasDisplay = displayPresent;
  }
  // The debug screen as JSON (GET /api/screen), for the serial API.
  void SetScreenJson(std::function<String()> json) { screenJson = json; }
  // The web API over the serial console (control/ActionsApi.cpp): the body of
  // a GET route, with the HTTP status it would have.
  String ApiGet(const String &path, int &status);
  // Self-test (control/SelfTest): the "selftest" command.
  void SetSelfTest(SelfTest *test) { selfTest = test; }
  // Lot F2.6: "sleep" command and the sleep state in /api/status.
  void SetSleep(Sleep *sleepIn) { sleep = sleepIn; }
  // Called at the end of ApplyAllSettings (the debug screen reloads its own settings).
  void SetSettingsListener(std::function<void()> listener) { settingsListener = listener; }
  bool IsFrench() const;
  // GET /api/selftest: summary and one line per check (read-only, any task).
  String SelfTestReport() const;
  // GET /api/scripts: ["demo", ...] (the files of /scripts on LittleFS).
  String ScriptsJson() const;
  // GET /api/profiles: ["salon", ...] (the files of /profiles on LittleFS).
  String ProfilesJson() const;
  bool IsScriptRunning() const { return scriptRunning; }
  // Snapshot for the display and the status API. The animation is owned by loop().
  personality::Frame PersonalityFrame();

private:
  bool CanDisplayPersonality();
  bool cuePlaying = false;
  uint32_t lastExpressionMs = 0;
  personality::Show show;
  personality::Frame lastFrame;
  portMUX_TYPE frameLock = portMUX_INITIALIZER_UNLOCKED;
  String CmdPersonality(const String &args);
  void UpdatePersonality(bool immediate = false);
  void StopPersonality();
  void PublishPersonality();
  String PersonalityJson();
  bool AllowedDuringShow(commands::Id id) const;

  // ---- Actions.cpp: dispatch, settings, system, audio, network, status
  // Tests need the state machine stopped (Manual). False (and a message) if not possible.
  bool EnterTestMode(String &error);
  void ReadConsole();
  // "api get <id> <path>" / "api cmd <id> <line>" from the console: one framed answer.
  void SerialApi(const String &args);
  void SaveVolume();
  String CmdHelp(const String &args);
  String CmdStatus(const String &args);
  String CmdAim(const String &args);
  String CmdScan(const String &args);
  String CmdFlt(const String &args);
  String CmdResetReason(const String &args);
  String CmdCrashlog(const String &args);
  String CmdCoredump(const String &args);
  String CmdGet(const String &args);
  String CmdSet(const String &args);
  String CmdResetSettings(const String &args);
  String CmdFactoryReset(const String &args);
  String CmdMute(const String &args);
  String CmdVolume(const String &args);
  String CmdGain(const String &args);
  String CmdTone(const String &args);
  String CmdShot(const String &args);
  String CmdWifi(const String &args);
  String CmdTime(const String &args);
  String CmdReboot(const String &args);
  String CmdResume(const String &args);
  String CmdDemo(const String &args);
  String CmdPower(const String &args);
  String CmdKey(const String &args);
  String CmdScreen(const String &args);
  String CmdSelfTest(const String &args);
  String CmdSleep(const String &args);
  String CmdStats(const String &args);

  // ---- ActionsTools.cpp: radar simulation and dump, cycle history, scenarios, GitHub update
  String CmdRadar(const String &args);
  String CmdHistory(const String &args);
  String CmdFaults(const String &args);
  String CmdFriend(const String &args);
  String CmdProfile(const String &args);
  String CmdScript(const String &args);
  String CmdUpdate(const String &args);
  void UpdateScript(ulong now);
  void StopScript(const char *why);

  // ---- ActionsHardware.cpp: servos, wings, guns, LEDs, voice, calibration, reports
  void LimitToChannel(uint8_t index);
  String WingOrGun(bool wing, const String &args);
  String CmdImu(const String &args);
  String CmdHall(const String &args);
  String CmdInputs(const String &args);
  String CmdServo(const String &args);
  String CmdServos(const String &args);
  String CmdWing(const String &args);
  String CmdGun(const String &args);
  String CmdWings(const String &args);
  String CmdGuns(const String &args);
  String CmdFire(const String &args);
  String CmdReload(const String &args);
  String DartsReport();
  String CmdTrim(const String &args);
  String CmdLed(const String &args);
  String CmdVoice(const String &args);
  String CmdCal(const String &args);
  // "aim test": rotation Z turns +20 deg, the target angle is read before and
  // after; the sign of the change sets AimZInvert (radar on the turning head).
  String StartAimTest();
  void UpdateAimTest(ulong now);
  // "cal hall auto left|right": the wing runs to each end until its Hall
  // value stops changing, then the thresholds are computed and saved.
  String StartHallAuto(const String &side);
  void UpdateHallAuto(ulong now);

  // ---- ActionsLab.cpp: pins, rails, sweeps, load test
  String PinsReport() const;
  String PinReport(uint8_t pin) const;
  String RailsReport() const;
  String CmdPins(const String &args);
  String CmdRails(const String &args);
  String CmdRail(const String &args);
  String CmdSweep(const String &args);
  String CmdLoadTest(const String &args);
  void UpdateSweep(ulong now);
  void UpdateLoadTest(ulong now);
  void CancelLabTests();

  // Debug menu: receives the keys of the "key" command (virtual buttons).
  std::function<void(logic::MenuKey)> keyHandler;
  // Debug menu: text of the screen for the "screen" command.
  std::function<String()> screenText;
  std::function<String()> screenJson;
  std::function<bool()> hasDisplay;
  std::function<void()> settingsListener;
  SelfTest *selfTest = nullptr;
  Sleep *sleep = nullptr;

  bool shotPending = false;
  ulong shotStopAt = 0;
  uint16_t hallCapture[2][2] = {}; // [left, right][open, closed]
  bool hallCaptured[2][2] = {};

  // L2: servo sweep 0 -> 180 -> 0 degrees
  int8_t sweepChannel = -1;
  ulong sweepStart = 0;
  ulong sweepDuration = 0;
  ulong sweepLastWrite = 0;

  // L4: load test phases
  enum class LoadPhase { Off, Attaching, Holding, Returning };
  LoadPhase loadPhase = LoadPhase::Off;
  ulong loadPhaseAt = 0;
  ulong loadGapMs = 0;

  // aim test
  enum class AimTestPhase { Off, Before, Turning, After };
  AimTestPhase aimTestPhase = AimTestPhase::Off;
  ulong aimTestAt = 0;
  float aimTestSum = 0;
  uint16_t aimTestSamples = 0;
  float aimTestBefore = 0;

  // cal hall auto
  enum class HallAutoPhase { Off, Opening, Closing };
  HallAutoPhase hallAutoPhase = HallAutoPhase::Off;
  bool hallAutoLeft = true;
  ulong hallAutoAt = 0;
  ulong hallAutoSampleAt = 0;
  uint16_t hallAutoRecent[8] = {};
  uint8_t hallAutoCount = 0;

  // scripts (scenarios on LittleFS)
  File scriptFile;
  bool scriptRunning = false;
  ulong scriptWaitUntil = 0;
  uint16_t scriptLine = 0;

  Turret *turret = nullptr;
  StateMachine *stateMachine = nullptr;
  AccessPoint *accessPoint = nullptr;
  Station *station = nullptr;
  QueueHandle_t queue = nullptr;
  char consoleLine[128];
  size_t consoleLength = 0;
  ulong rebootAt = 0;
  bool rebootPending = false;
  // "volume": NVS write deferred until the knob has stopped.
  static const ulong VOLUME_SAVE_DELAY_MS = 2000;
  bool volumeSavePending = false;
  ulong volumeSaveAt = 0;
  std::atomic<bool> otaRequested{false};
  std::atomic<bool> otaReady{false};
};

// Shared by the three Actions*.cpp files.
String FirstWord(const String &text, String &rest);
