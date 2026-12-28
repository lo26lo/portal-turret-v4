// Radar simulation and raw dump, cycle history, scenarios (scripts on
// LittleFS) and the firmware update from GitHub. Dispatch: Actions.cpp.
#include "Actions.h"

#include "board/Board.h"
#include "board/Log.h"
#include "logic/LogPrivacy.h"
#include "logic/Json.h"
#include "states/StateMachine.h"
#include "web/Updater.h"
#include <LittleFS.h>

namespace {
const ulong RADAR_ALIVE_MS = 3000;
const char *SCRIPT_DIR = "/scripts";
const ulong SCRIPT_WAIT_MAX_MS = 60000;
const uint16_t SCRIPT_LINES_MAX = 500; // a runaway file stops here
} // namespace

// ------------------------------------------------------------------ radar

// radar: report; radar sim <x> <y> [speed]: one simulated target (the
// firing cycle can be tried without a radar); radar sim off; radar raw [on|off].
String Actions::CmdRadar(const String &args) {
  Radar &radar = turret->radar;
  String rest;
  String what = FirstWord(args, rest);
  if (what == "sim") {
    if (rest == "off") {
      radar.ClearSimulation();
      return "radar simulation off";
    }
    String yText, speedText;
    String xText = FirstWord(rest, yText);
    String y = FirstWord(yText, speedText);
    if (xText.length() == 0 || y.length() == 0) {
      return "usage: radar sim <x mm> <y mm> [cm/s] | radar sim off";
    }
    long xMm = xText.toInt(), yMm = y.toInt(), speed = speedText.toInt();
    if (xMm < -8000 || xMm > 8000 || yMm < 0 || yMm > 8000 || speed < -2000 || speed > 2000) {
      return "radar sim: x -8000..8000 mm, y 0..8000 mm, speed -2000..2000 cm/s";
    }
    radar.SetSimulation((int16_t)xMm, (int16_t)yMm, (int16_t)speed);
    return "radar: simulated target at x " + String(xMm) + ", y " + String(yMm) + " mm, " + String(speed) +
           " cm/s (a frame every 100 ms; radar sim off to stop)";
  }
  if (what == "raw") {
    bool on = rest != "off";
    radar.SetRawDump(on);
    return on ? "radar raw dump on (5 s, see the log)" : "radar raw dump off";
  }
  if (what.length() > 0) {
    return "usage: radar [sim <x mm> <y mm> [cm/s] | sim off | raw [on|off]]";
  }
  String out = String("radar ") + (radar.IsRunning() ? "running" : "stopped") + ", " +
               (radar.IsAlive(RADAR_ALIVE_MS) ? "alive" : "SILENT") + "; bytes " + String(radar.GetByteCount()) +
               ", frames " + String(radar.GetFrameCount()) + ", bad " + String(radar.GetBadFrameCount()) +
               (radar.IsSimulated() ? "; SIMULATED target" : "") + (radar.IsRawDumping() ? "; raw dump on" : "") +
               (turret->eyeLink.IsEnabled() ? "; eye link: " + String(turret->eyeLink.GetFrameCount()) + " frames sent"
                                            : String("")) +
               "; targets " + String(radar.GetTargetCount());
  for (uint8_t i = 0; i < TRACK_COUNT; i++) {
    const RadarTarget &t = radar.GetTarget(i);
    if (t.available) {
      out += "\n  " + String(i) + ": x " + String(t.x) + " y " + String(t.y) + " mm, " + String(t.speed) + " cm/s" +
             (radar.IsInZone(t) ? ", in zone" : "");
    }
  }
  return out;
}

// ------------------------------------------------------------------ history

String Actions::CmdHistory(const String &) {
  Stats &stats = turret->stats;
  String out = "cycles this session: " + String(stats.GetSessionCycles()) + ", total " +
               String(stats.GetTotalCycles()) + "; history file " + String(stats.HistorySize()) +
               " bytes (GET /api/history)\n";
  String recent = stats.RecentCycles(10);
  return out + (recent.length() ? recent : String("  none since boot\n"));
}

// ------------------------------------------------------------------ faults

// Active faults, then the last lines of /faults.csv (every fault that appeared).
String Actions::CmdFaults(const String &) {
  Board &board = turret->board;
  String out = "active:";
  bool any = false;
  for (uint8_t n = 1; n <= logic::FAULT_COUNT; n++) {
    if (board.GetFaults() & (1u << (n - 1))) {
      out += " " + String(n) + " (" + Board::FaultName((Fault)n) + ")";
      any = true;
    }
  }
  out += any ? "" : " none";
  File file = LittleFS.open(Board::FAULTS_FILE, FILE_READ);
  if (!file) {
    return out + "\nno fault recorded yet (GET /api/faults)";
  }
  // The last ten lines of the file (it is small: 16 kB at most).
  String text = file.readString();
  file.close();
  int lines = 0;
  int cut = text.length();
  while (cut > 0 && lines < 11) {
    int previous = text.lastIndexOf('\n', cut - 2);
    if (previous < 0) {
      cut = 0;
      break;
    }
    cut = previous + 1;
    lines++;
  }
  return out + "\nrecorded (time, uptime s, fault, name), last ones:\n" + text.substring(cut);
}

// ------------------------------------------------------------------ scripts

// /scripts/<name>.txt on LittleFS (pio run -t uploadfs): one console command
// per line, "wait <ms>" pauses, "#" starts a comment. Runs from loop(), one
// line at a time, so the turret stays responsive; "script stop", a power
// fault or "resume" ends it.
String Actions::ScriptsJson() const {
  String out;
  logic::JsonWriter<String> json(out);
  json.BeginArray();
  File dir = LittleFS.open(SCRIPT_DIR);
  if (dir && dir.isDirectory()) {
    for (File file = dir.openNextFile(); file; file = dir.openNextFile()) {
      String name = file.name();
      if (!file.isDirectory() && name.endsWith(".txt")) {
        json.String(name.substring(0, name.length() - 4).c_str());
      }
    }
  }
  json.EndArray();
  return out;
}

String Actions::CmdScript(const String &args) {
  String name;
  String what = FirstWord(args, name);
  if (what == "stop") {
    bool was = scriptRunning;
    StopScript("stopped");
    return was ? "script stopped" : "no script running";
  }
  if (what == "run") {
    if (name.length() == 0 || name.indexOf('/') >= 0 || name.indexOf("..") >= 0) {
      return "usage: script run <name> (the files of /scripts, see: script)";
    }
    if (name.endsWith(".txt")) {
      name = name.substring(0, name.length() - 4);
    }
    StopScript("replaced");
    scriptFile = LittleFS.open(String(SCRIPT_DIR) + "/" + name + ".txt", FILE_READ);
    if (!scriptFile) {
      return "script: no /scripts/" + name + ".txt on LittleFS (pio run -t uploadfs)";
    }
    scriptRunning = true;
    scriptWaitUntil = millis();
    scriptLine = 0;
    return "script " + name + ": running (script stop to end it)";
  }
  if (what.length() > 0) {
    return "usage: script [run <name> | stop]";
  }
  String list = ScriptsJson();
  return "scripts on LittleFS: " + (list == "[]" ? String("none (/scripts/<name>.txt)") : list) +
         (scriptRunning ? "\nrunning: line " + String(scriptLine) : String(""));
}

void Actions::StopScript(const char *why) {
  if (!scriptRunning) {
    return;
  }
  scriptRunning = false;
  scriptFile.close();
  Log.printf("script: %s\n", why);
}

void Actions::UpdateScript(ulong now) {
  if (!scriptRunning || (long)(now - scriptWaitUntil) < 0) {
    return;
  }
  // One line per call: a long script never holds loop() for long.
  while (scriptRunning) {
    if (!scriptFile.available()) {
      StopScript("done");
      return;
    }
    String line = scriptFile.readStringUntil('\n');
    scriptLine++;
    if (scriptLine > SCRIPT_LINES_MAX) {
      StopScript("too long (500 lines), stopped");
      return;
    }
    line.trim();
    if (line.length() == 0 || line[0] == '#') {
      continue;
    }
    String rest;
    String word = FirstWord(line, rest);
    if (word.equalsIgnoreCase("wait")) {
      long ms = rest.toInt();
      scriptWaitUntil = now + (ulong)constrain(ms, 0L, (long)SCRIPT_WAIT_MAX_MS);
      return;
    }
    Log.printf("script> %.*s\n", logic::LogPrefixLength(line.c_str()), line.c_str());
    Log.println(Execute(line)); // may itself stop or replace the script
    return;
  }
}

// ------------------------------------------------------------------ friend mode

String Actions::CmdFriend(const String &args) {
  Board &board = turret->board;
  if (args == "off") {
    board.SetFriend(0);
    return "friend mode off: targets are targets again";
  }
  long minutes = args.length() ? args.toInt() : turret->settings.GetInt(SettingId::FriendMin);
  if (minutes <= 0 || minutes > 1440) {
    return "usage: friend [minutes|off]";
  }
  board.SetFriend((uint32_t)minutes * 60000u);
  return "friend mode for " + String(minutes) + " min: a target gets the \"" +
         Audio::VoiceName((Voice)turret->settings.GetInt(SettingId::FriendVoice)) + "\" line instead of a cycle";
}

// ------------------------------------------------------------------ settings profiles

namespace {
const char *PROFILE_DIR = "/profiles";

bool IsProfileName(const String &name) {
  if (name.length() == 0 || name.length() > 24) {
    return false;
  }
  for (size_t i = 0; i < name.length(); i++) {
    char c = name[i];
    if (!isalnum(c) && c != '-' && c != '_') {
      return false;
    }
  }
  return true;
}
} // namespace

String Actions::ProfilesJson() const {
  String out;
  logic::JsonWriter<String> json(out);
  json.BeginArray();
  File dir = LittleFS.open(PROFILE_DIR);
  if (dir && dir.isDirectory()) {
    for (File file = dir.openNextFile(); file; file = dir.openNextFile()) {
      String name = file.name();
      if (!file.isDirectory() && name.endsWith(".txt")) {
        json.String(name.substring(0, name.length() - 4).c_str());
      }
    }
  }
  json.EndArray();
  return out;
}

// /profiles/<name>.txt: one "Key=value" per line, every setting but the
// passwords. "load" applies them like "set" (saved in NVS at once).
String Actions::CmdProfile(const String &args) {
  String name;
  String what = FirstWord(args, name);
  if (what.length() == 0) {
    String list = ProfilesJson();
    return "profiles on LittleFS: " + (list == "[]" ? String("none") : list);
  }
  if (!IsProfileName(name)) {
    return "usage: profile save|load|delete <name> (letters, digits, - and _)";
  }
  String path = String(PROFILE_DIR) + "/" + name + ".txt";
  Settings &settings = turret->settings;
  if (what == "save") {
    if (!LittleFS.exists(PROFILE_DIR)) {
      LittleFS.mkdir(PROFILE_DIR);
    }
    File file = LittleFS.open(path, FILE_WRITE);
    if (!file) {
      return "profile: cannot write " + path + " (LittleFS mounted?)";
    }
    for (size_t i = 0; i < SETTING_COUNT; i++) {
      const SettingsEntry &entry = settings.entries[i];
      if (Settings::IsSecret(ToSettingId(i))) {
        continue;
      }
      file.print(entry.key);
      file.print('=');
      switch (entry.type) {
      case SettingType::Int: file.println(entry.value.valueInt); break;
      case SettingType::Bool: file.println(entry.value.valueBool ? "true" : "false"); break;
      case SettingType::Str: file.println(entry.value.valueString); break;
      }
    }
    file.close();
    return "profile " + name + " saved";
  }
  if (what == "load") {
    File file = LittleFS.open(path, FILE_READ);
    if (!file) {
      return "profile: no /profiles/" + name + ".txt";
    }
    int applied = 0, refused = 0;
    while (file.available()) {
      String line = file.readStringUntil('\n');
      line.trim();
      int equal = line.indexOf('=');
      if (equal <= 0) {
        continue;
      }
      SettingId id;
      if (!settings.FindId(line.substring(0, equal).c_str(), id) || Settings::IsSecret(id)) {
        refused++;
        continue;
      }
      if (settings.SetFromString(id, line.substring(equal + 1).c_str())) {
        applied++;
      } else {
        refused++;
      }
    }
    file.close();
    ApplyAllSettings();
    return "profile " + name + " loaded: " + String(applied) + " settings applied, " + String(refused) +
           " refused; WiFi settings apply at the next boot";
  }
  if (what == "delete") {
    return LittleFS.remove(path) ? "profile " + name + " deleted" : "profile: no /profiles/" + name + ".txt";
  }
  return "usage: profile [save <name> | load <name> | delete <name>]";
}

// ------------------------------------------------------------------ update from GitHub

String Actions::CmdUpdate(const String &args) {
  if (args == "now") {
    String refused;
    if (!Updater::CanInstall(refused)) {
      return refused;
    }
    // Never returns on success (the turret restarts into the new firmware);
    // on failure it restarts too (everything was shut down first).
    return Updater::Install(*this);
  }
  if (args.length() == 0 || args == "check") {
    return Updater::Check();
  }
  return "usage: update [check|now]";
}
