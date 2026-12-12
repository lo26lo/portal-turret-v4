#include "TurretWebServer.h"

#include "board/CoreDump.h"
#include "board/Log.h"
#include "control/Actions.h"
#include "audio/Audio.h"
#include "board/Board.h"
#include "control/Stats.h"
#include "logic/Json.h"
#include <LittleFS.h>
#include "settings/Settings.h"
#include "web/Station.h"
#include "web/VoiceUpload.h"
#include "web/page_gz.h" // generated from web/page/index.html by scripts/embed_page.py

namespace {

const char *DEFAULT_USERNAME = "Admin";
const char *DEFAULT_PASSWORD = "1234";

const char *TypeName(SettingType type) {
  switch (type) {
  case SettingType::Int: return "int";
  case SettingType::Bool: return "bool";
  case SettingType::Str: return "string";
  }
  return "unknown";
}

void WriteValue(logic::JsonWriter<String> &json, const SettingsEntry &entry, bool current) {
  switch (entry.type) {
  case SettingType::Int: json.Int(current ? entry.value.valueInt : entry.defaultInt); break;
  case SettingType::Bool: json.Bool(current ? entry.value.valueBool : entry.defaultInt != 0); break;
  case SettingType::Str: json.String(current ? entry.value.valueString : entry.defaultString); break;
  }
}

// {"queued":1} with 202, or {"queued":0} with 503 when the command queue is full.
void SendQueued(AsyncWebServerRequest *request, bool queued) {
  request->send(queued ? 202 : 503, "application/json", queued ? "{\"queued\":1}" : "{\"queued\":0}");
}

} // namespace

// GET /api/settings: everything the page needs to build its forms (plan §10.2).
// "reboot": true = applied at the next boot (WiFi group). The password is never sent.
String ToJson(Settings *settings) {
  String out;
  out.reserve(SETTING_COUNT * 160);
  logic::JsonWriter<String> json(out);
  json.BeginArray();
  for (size_t i = 0; i < SETTING_COUNT; i++) {
    const SettingsEntry &entry = settings->entries[i];
    bool secret = Settings::IsSecret(ToSettingId(i));
    json.BeginObject();
    json.Key("key").String(entry.key);
    json.Key("label").String(entry.label);
    json.Key("group").String(entry.group);
    json.Key("type").String(TypeName(entry.type));
    json.Key("value");
    if (secret) {
      json.String("");
    } else {
      WriteValue(json, entry, true);
    }
    json.Key("default");
    if (secret) {
      json.String("");
    } else {
      WriteValue(json, entry, false);
    }
    if (entry.type == SettingType::Int) {
      json.Key("min").Int(entry.min);
      json.Key("max").Int(entry.max);
    }
    // A choice: the names of values 0..n-1 (the page shows a drop-down list).
    if (entry.options != nullptr) {
      json.Key("options").BeginArray();
      char name[SETTING_STRING_MAX];
      for (int32_t n = 0; OptionName(entry.options, n, name, sizeof(name)); n++) {
        json.String(name);
      }
      json.EndArray();
    }
    json.Key("reboot").Bool(strcmp(entry.group, "WiFi") == 0);
    if (secret) {
      json.Key("secret").Bool(true);
    }
    json.EndObject();
  }
  json.EndArray();
  return out;
}

// Scenario and profile names: letters, digits, - and _ (no path, no dot).
bool IsScriptName(const String &name) {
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

// A voice file lives directly in one of the voice folders and is an .mp3.
bool IsVoiceFolder(const String &folder) {
  for (int i = 0; i < (int)Voice::Count; i++) {
    if (("/" + folder) == Audio::VoiceFolder((Voice)i)) {
      return true;
    }
  }
  return false;
}

bool IsVoicePath(const String &path) {
  int slash = path.lastIndexOf('/');
  if (slash < 1 || path.indexOf("..") >= 0 || path.length() > 64) {
    return false;
  }
  String name = path.substring(slash + 1);
  name.toLowerCase();
  return IsVoiceFolder(path.substring(1, slash)) && name.endsWith(".mp3") && name.length() > 4;
}

// The request owns its handle and metadata. On disconnect the request
// object still exists, but a response handler may never have been called.
static void DiscardVoiceUpload(AsyncWebServerRequest *request) {
  request->_tempFile.close();
  const String &temp = request->getAttribute("voiceTemp");
  if (temp.length() && LittleFS.exists(temp)) {
    LittleFS.remove(temp);
  }
}

// {"folders":[{"voice":"activate","folder":"/01_activate","files":[{"name":..,"size":..}]}],"used":..,"total":..}
String VoicesJson() {
  String out;
  logic::JsonWriter<String> json(out);
  json.BeginObject();
  json.Key("folders").BeginArray();
  for (int i = 0; i < (int)Voice::Count; i++) {
    json.BeginObject();
    json.Key("voice").String(Audio::VoiceName((Voice)i));
    json.Key("folder").String(Audio::VoiceFolder((Voice)i));
    json.Key("files").BeginArray();
    File dir = LittleFS.open(Audio::VoiceFolder((Voice)i));
    if (dir && dir.isDirectory()) {
      for (File file = dir.openNextFile(); file; file = dir.openNextFile()) {
        String name = file.name();
        name.toLowerCase();
        if (!file.isDirectory() && name.endsWith(".mp3")) {
          json.BeginObject();
          json.Key("name").String(file.name());
          json.Key("size").Uint(file.size());
          json.EndObject();
        }
      }
    }
    json.EndArray();
    json.EndObject();
  }
  json.EndArray();
  json.Key("used").Uint(LittleFS.usedBytes());
  json.Key("total").Uint(LittleFS.totalBytes());
  json.EndObject();
  return out;
}

// Cross-site request forgery: a browser sends an Origin header with every
// POST; it must name this very server (the page's own origin). A request
// without Origin (curl, the OTA upload command) is not from a browser page.
bool TurretWebServer::OriginAllowed(AsyncWebServerRequest *request) {
  if (!request->hasHeader("Origin")) {
    return true;
  }
  String origin = request->getHeader("Origin")->value();
  String expected = "http://" + request->host();
  return origin.equalsIgnoreCase(expected);
}

TurretWebServer::TurretWebServer() : webServer(80) {}

void TurretWebServer::Initialize(Settings &settingsIn, Actions &actionsIn, Station &stationIn) {
  settings = &settingsIn;
  actions = &actionsIn;
  station = &stationIn;

  // Settings::Set already refuses a bad login; this covers a bad NVS value.
  strlcpy(username, settings->GetString(SettingId::WebUser), sizeof(username));
  if (strlen(username) == 0 || strchr(username, ':') != nullptr) {
    strlcpy(username, DEFAULT_USERNAME, sizeof(username));
  }
  strlcpy(password, settings->GetString(SettingId::WebPassword), sizeof(password));
  if (strlen(password) < 4) {
    strlcpy(password, DEFAULT_PASSWORD, sizeof(password));
  }

  // HTTP Basic on every route (D7). Note: the middleware runs after the body
  // has been received; /update checks the credentials itself (web/Ota.cpp).
  auth.setUsername(username);
  auth.setPassword(password);
  auth.setRealm("Portal Turret");
  auth.setAuthType(AsyncAuthType::AUTH_BASIC);
  auth.generateHash();
  webServer.addMiddleware(&auth);
  // Writes only from the page itself (or from a tool without Origin): a
  // malicious page opened on a phone connected to the turret could otherwise
  // post commands with the browser's remembered credentials.
  webServer.addMiddleware([](AsyncWebServerRequest *request, ArMiddlewareNext next) {
    if (request->method() != HTTP_GET && !OriginAllowed(request)) {
      request->send(403, "text/plain", "cross-site request refused");
      return;
    }
    next();
  });

  webServer.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
    AsyncWebServerResponse *response = request->beginResponse(200, "text/html", PAGE_GZ, PAGE_GZ_LEN);
    response->addHeader("Content-Encoding", "gzip");
    response->addHeader("Cache-Control", "no-cache");
    request->send(response);
  });

  webServer.on("/api/status", HTTP_GET, [this](AsyncWebServerRequest *request) {
    request->send(200, "application/json", actions->StatusJson());
  });

  webServer.on("/api/settings", HTTP_GET,
               [this](AsyncWebServerRequest *request) { request->send(200, "application/json", ToJson(settings)); });

  // The lists of the page (fault names, axes, voices, servos), from the firmware.
  webServer.on("/api/meta", HTTP_GET,
               [this](AsyncWebServerRequest *request) { request->send(200, "application/json", actions->MetaJson()); });

  // Form-encoded key=value pairs; each becomes a "set" command for loop().
  webServer.on("/api/settings", HTTP_POST, [this](AsyncWebServerRequest *request) {
    int queued = 0;
    int refused = 0;
    for (size_t i = 0; i < request->params(); i++) {
      const AsyncWebParameter *param = request->getParam(i);
      if (!param->isPost()) {
        continue;
      }
      if (actions->Enqueue("set " + param->name() + " " + param->value())) {
        queued++;
      } else {
        refused++;
      }
    }
    request->send(refused ? 503 : 202, "application/json",
                  "{\"queued\":" + String(queued) + ",\"refused\":" + String(refused) + "}");
  });

  webServer.on("/api/settings/reset", HTTP_POST, [this](AsyncWebServerRequest *request) {
    String group = request->hasParam("group", true) ? request->getParam("group", true)->value() : String("");
    SendQueued(request, actions->Enqueue("reset-settings " + group));
  });

  // Same commands as the serial console; the answers go to the log.
  webServer.on("/api/action", HTTP_POST, [this](AsyncWebServerRequest *request) {
    if (!request->hasParam("cmd", true)) {
      request->send(400, "application/json", "{\"error\":\"cmd missing\"}");
      return;
    }
    SendQueued(request, actions->Enqueue(request->getParam("cmd", true)->value()));
  });

  // First WiFi setup: networks found by "wifi scan".
  webServer.on("/api/wifi/scan", HTTP_GET, [this](AsyncWebServerRequest *request) {
    request->send(200, "application/json",
                  String("{\"scanning\":") + (station->IsScanning() ? "true" : "false") +
                      ",\"networks\":" + station->ScanJson() + "}");
  });

  // Captive portal: the connectivity checks of Android, iOS / macOS and Windows
  // are redirected to the page, so the phone opens it after joining the access
  // point. No credentials here (a 401 would not open the page); the page asks.
  const char *probes[] = {
      "/generate_204", "/gen_204", "/hotspot-detect.html", "/library/test/success.html", "/connecttest.txt",
      "/ncsi.txt",     "/fwlink"};
  for (const char *probe : probes) {
    webServer.on(probe, HTTP_ANY, [](AsyncWebServerRequest *request) { request->redirect("http://192.168.4.1/"); })
        .skipServerMiddlewares();
  }

  // Lot IM: the six text lines of the debug screen (OLED or not).
  webServer.on("/api/screen", HTTP_GET, [this](AsyncWebServerRequest *request) {
    request->send(200, "application/json",
                  screenProvider ? screenProvider() : String("{\"present\":false,\"menu\":false,\"lines\":[]}"));
  });

  // Self-test report (started with the "selftest" command).
  webServer.on("/api/selftest", HTTP_GET, [this](AsyncWebServerRequest *request) {
    request->send(200, "text/plain; charset=utf-8", actions->SelfTestReport());
  });

  // A3: log tail of the previous run, and the core dump (ELF, streamed in chunks).
  webServer.on("/api/crashlog", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send(200, "text/plain; charset=utf-8", CrashLog::PreviousRun());
  });
  webServer.on("/api/coredump", HTTP_GET, [](AsyncWebServerRequest *request) {
    size_t size = CoreDump::Size();
    if (size == 0) {
      request->send(404, "text/plain", "no core dump");
      return;
    }
    AsyncWebServerResponse *response = request->beginResponse(
        "application/octet-stream", size,
        [](uint8_t *buffer, size_t maxLen, size_t index) -> size_t { return CoreDump::Read(index, buffer, maxLen); });
    response->addHeader("Content-Disposition", "attachment; filename=\"coredump.elf\"");
    request->send(response);
  });
  webServer.on("/api/coredump/erase", HTTP_POST,
               [this](AsyncWebServerRequest *request) { SendQueued(request, actions->Enqueue("coredump erase")); });

  webServer.on("/api/log", HTTP_GET,
               [](AsyncWebServerRequest *request) { request->send(200, "text/plain; charset=utf-8", Log.Tail()); });

  // Scenarios on LittleFS (/scripts/<name>.txt), run with "script run <name>".
  webServer.on("/api/scripts", HTTP_GET, [this](AsyncWebServerRequest *request) {
    request->send(200, "application/json", actions->ScriptsJson());
  });
  // The text of one scenario (the PC client's editor), deletion, and upload
  // (multipart field "file", ?name=<name>: the editor's text as a file).
  webServer.on("/api/scripts/file", HTTP_GET, [](AsyncWebServerRequest *request) {
    String name = request->hasParam("name") ? request->getParam("name")->value() : String("");
    String path = "/scripts/" + name + ".txt";
    if (!IsScriptName(name) || !LittleFS.exists(path)) {
      request->send(404, "text/plain", "no such scenario");
      return;
    }
    request->send(LittleFS, path, "text/plain");
  });
  webServer.on("/api/scripts/delete", HTTP_POST, [this](AsyncWebServerRequest *request) {
    String name = request->hasParam("name", true) ? request->getParam("name", true)->value() : String("");
    String path = "/scripts/" + name + ".txt";
    if (!IsScriptName(name) || !LittleFS.exists(path)) {
      request->send(404, "text/plain", "no such scenario");
      return;
    }
    actions->Enqueue("script stop");
    request->send(LittleFS.remove(path) ? 200 : 500, "text/plain", "deleted");
  });
  webServer.on(
      "/api/scripts/upload", HTTP_POST,
      [this](AsyncWebServerRequest *request) {
        bool ok = uploadFile && uploadOk;
        if (uploadFile) {
          uploadFile.close();
        }
        request->send(ok ? 200 : 400, "text/plain", ok ? "uploaded" : uploadError);
        uploadOk = false;
      },
      [this](AsyncWebServerRequest *request, String filename, size_t index, uint8_t *data, size_t len, bool final) {
        if (index == 0) {
          uploadOk = false;
          uploadError = "refused";
          if (!request->authenticate(username, password) || !OriginAllowed(request)) {
            return;
          }
          String name = request->hasParam("name") ? request->getParam("name")->value() : String("");
          if (!IsScriptName(name)) {
            uploadError = "bad scenario name (letters, digits, - and _, 24 at most)";
            return;
          }
          if (!LittleFS.exists("/scripts")) {
            LittleFS.mkdir("/scripts");
          }
          uploadFile = LittleFS.open("/scripts/" + name + ".txt", FILE_WRITE);
          if (!uploadFile) {
            uploadError = "cannot create the file";
            return;
          }
          uploadOk = true;
        }
        if (!uploadOk) {
          return;
        }
        if (uploadFile.write(data, len) != len) {
          uploadOk = false;
          uploadError = "write failed (LittleFS full?)";
          uploadFile.close();
          return;
        }
        if (final) {
          uploadFile.close();
        }
      });
  // Settings profiles (/profiles/<name>.txt, "profile" command).
  webServer.on("/api/profiles", HTTP_GET, [this](AsyncWebServerRequest *request) {
    request->send(200, "application/json", actions->ProfilesJson());
  });
  // Faults that appeared (board/Board): CSV, 404 before the first one.
  webServer.on("/api/faults", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (!LittleFS.exists(Board::FAULTS_FILE)) {
      request->send(404, "text/plain", "no fault recorded");
      return;
    }
    request->send(LittleFS, Board::FAULTS_FILE, "text/csv");
  });

  // Voice lines on LittleFS (audio/Audio): the folders and their MP3 files,
  // one file to listen to, upload into a folder, deletion. The PC client's
  // Voices tab; "voice rescan" refreshes the firmware's counts afterwards.
  webServer.on("/api/voices", HTTP_GET,
               [](AsyncWebServerRequest *request) { request->send(200, "application/json", VoicesJson()); });
  webServer.on("/api/voices/file", HTTP_GET, [](AsyncWebServerRequest *request) {
    String path = request->hasParam("path") ? request->getParam("path")->value() : String("");
    if (!IsVoicePath(path) || !LittleFS.exists(path)) {
      request->send(404, "text/plain", "no such voice file");
      return;
    }
    request->send(LittleFS, path, "audio/mpeg");
  });
  webServer.on("/api/voices/delete", HTTP_POST, [this](AsyncWebServerRequest *request) {
    String path = request->hasParam("path", true) ? request->getParam("path", true)->value() : String("");
    if (!IsVoicePath(path) || !LittleFS.exists(path)) {
      request->send(404, "text/plain", "no such voice file");
      return;
    }
    actions->Enqueue("voice stop");
    bool ok = LittleFS.remove(path);
    actions->Enqueue("voice rescan");
    request->send(ok ? 200 : 500, "text/plain", ok ? "deleted" : "delete failed");
  });
  // POST /api/voices/upload?folder=01_activate, multipart field "file": the
  // MP3 is written while it arrives (the body comes before the middlewares,
  // so the credentials and the origin are checked here, like /update).
  webServer.on(
      "/api/voices/upload", HTTP_POST,
      [this](AsyncWebServerRequest *request) {
        String error = request->getAttribute("voiceError");
        if (!error.length() && request->hasAttribute("voiceBytes")) {
          const char *reason =
              VoiceUpload::Commit(LittleFS, request->getAttribute("voiceTemp"), request->getAttribute("voicePath"),
                                  request->getAttribute("voiceBytes", 0L));
          if (!reason) {
            if (!actions->Enqueue("voice rescan")) {
              request->send(503, "text/plain", "file saved but the voice catalogue could not be refreshed");
              return;
            }
            request->send(200, "text/plain", "uploaded");
            return;
          }
          error = reason;
        }
        DiscardVoiceUpload(request);
        request->send(400, "text/plain", error.length() ? error : String("incomplete voice upload"));
      },
      [this](AsyncWebServerRequest *request, String filename, size_t index, uint8_t *data, size_t len, bool final) {
        if (request->hasAttribute("voiceError")) {
          return;
        }
        File &file = request->_tempFile;
        if (index == 0) {
          if (request->hasAttribute("voiceTemp")) {
            request->setAttribute("voiceError", "only one file per upload");
            return;
          }
          if (!request->authenticate(username, password) || !OriginAllowed(request)) {
            request->setAttribute("voiceError", "refused");
            return;
          }
          String folder = request->hasParam("folder") ? request->getParam("folder")->value() : String("");
          String path = "/" + folder + "/" + filename.substring(filename.lastIndexOf('/') + 1);
          if (!IsVoicePath(path) || !IsVoiceFolder(folder)) {
            request->setAttribute("voiceError", "bad folder or file name (an .mp3 in a voice folder)");
            return;
          }
          size_t space = LittleFS.totalBytes() - LittleFS.usedBytes();
          if (space < 4096 || request->contentLength() > space - 4096) {
            request->setAttribute("voiceError", "not enough space on LittleFS");
            return;
          }
          String temp = "/.voice-" + String((unsigned long)request, HEX) + ".tmp";
          request->setAttribute("voiceTemp", temp.c_str());
          request->setAttribute("voicePath", path.c_str());
          request->onDisconnect([request]() { DiscardVoiceUpload(request); });
          file = LittleFS.open(temp, FILE_WRITE);
        }
        if (!file || file.position() != index || (len && file.write(data, len) != len)) {
          request->setAttribute("voiceError", "voice file write failed");
          DiscardVoiceUpload(request);
          return;
        }
        if (final) {
          file.close();
          request->setAttribute("voiceBytes", (long)(index + len));
        }
      });

  // Firing cycle history (control/Stats): CSV, 404 before the first cycle.
  webServer.on("/api/history", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (!LittleFS.exists(Stats::HISTORY_FILE)) {
      request->send(404, "text/plain", "no cycle yet");
      return;
    }
    request->send(LittleFS, Stats::HISTORY_FILE, "text/csv");
  });

  webServer.on("/api/reboot", HTTP_POST,
               [this](AsyncWebServerRequest *request) { SendQueued(request, actions->Enqueue("reboot")); });

  webServer.begin();
}
