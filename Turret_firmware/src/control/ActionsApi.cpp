// The web API over the serial console (USB), for the PC client connected by
// a COM port instead of WiFi. A console line "api get <id> <path>" answers
// the JSON (or text) of the web route <path>; "api cmd <id> <command line>"
// runs a console command and answers its text. Each answer is one frame,
// written to Serial in a single locked write, so log lines never cut it:
//
//   \x1e@API <id> <status> <length>\n<length bytes>\n
//
// <status> is the HTTP status the web route would give (200, 404...). The
// frames do not go to the RAM log (/api/log), only to the USB console.
// Not over serial: the binary routes (core dump, voice files) and the uploads
// (firmware, voices, scenarios): the PC client says so.
#include "Actions.h"

#include "board/Board.h"
#include "board/CoreDump.h"
#include "board/Log.h"
#include "control/Stats.h"
#include "web/TurretWebServer.h"
#include <LittleFS.h>

namespace {
String ReadFile(const char *path, int &status) {
  File file = LittleFS.open(path, FILE_READ);
  if (!file) {
    status = 404;
    return "not found";
  }
  String text = file.readString();
  file.close();
  return text;
}

// Value of ?name= in a path, "" if none.
String QueryValue(const String &path, const char *key) {
  String needle = String(key) + "=";
  int start = path.indexOf(needle);
  if (start < 0) {
    return String();
  }
  start += needle.length();
  int end = path.indexOf('&', start);
  return end < 0 ? path.substring(start) : path.substring(start, end);
}
} // namespace

String Actions::ApiGet(const String &path, int &status) {
  status = 200;
  String route = path;
  int query = route.indexOf('?');
  if (query >= 0) {
    route = route.substring(0, query);
  }
  if (route == "/api/status") {
    return StatusJson();
  }
  if (route == "/api/meta") {
    return MetaJson();
  }
  if (route == "/api/settings") {
    return ToJson(&turret->settings);
  }
  if (route == "/api/screen") {
    return screenJson ? screenJson() : String("{\"present\":false,\"menu\":false,\"lines\":[]}");
  }
  if (route == "/api/scripts") {
    return ScriptsJson();
  }
  if (route == "/api/scripts/file") {
    String name = QueryValue(path, "name");
    if (!IsScriptName(name)) {
      status = 404;
      return "no such scenario";
    }
    return ReadFile(("/scripts/" + name + ".txt").c_str(), status);
  }
  if (route == "/api/profiles") {
    return ProfilesJson();
  }
  if (route == "/api/voices") {
    return VoicesJson();
  }
  if (route == "/api/selftest") {
    return SelfTestReport();
  }
  if (route == "/api/log") {
    return Log.Tail();
  }
  if (route == "/api/crashlog") {
    return CrashLog::PreviousRun();
  }
  if (route == "/api/history") {
    return ReadFile(Stats::HISTORY_FILE, status);
  }
  if (route == "/api/faults") {
    return ReadFile(Board::FAULTS_FILE, status);
  }
  if (route == "/api/wifi/scan") {
    return String("{\"scanning\":") + (station->IsScanning() ? "true" : "false") +
           ",\"networks\":" + station->ScanJson() + "}";
  }
  status = 404;
  return "not available over the serial port: " + route;
}

// "api get <id> <path>" or "api cmd <id> <command line>".
void Actions::SerialApi(const String &args) {
  String rest;
  String what = FirstWord(args, rest);
  String payload;
  String id = FirstWord(rest, payload);
  int status = 200;
  String body;
  if (what == "get") {
    body = ApiGet(payload, status);
  } else if (what == "cmd") {
    body = Execute(payload);
  } else {
    status = 400;
    body = "usage: api get <id> <path> | api cmd <id> <command>";
  }
  String header = String("\x1e@API ") + id + " " + String(status) + " " + String(body.length()) + "\n";
  Log.WriteFrame(header, body);
}
