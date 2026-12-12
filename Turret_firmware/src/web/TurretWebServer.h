#pragma once

#include "WiFi.h"
#include "settings/Settings.h"
#include <ESPAsyncWebServer.h>
#include <FS.h>
#include <functional>

class Actions;
class Station;

// JSON builders shared with the serial API (control/ActionsApi.cpp).
String ToJson(Settings *settings); // GET /api/settings
String VoicesJson();               // GET /api/voices
bool IsScriptName(const String &name);

// Web page and JSON API (plan §10). Every route, the page included, needs
// HTTP Basic credentials: WebUser / WebPassword (factory Admin / 1234), separate
// from the WiFi password ApPassword. A POST from another origin (a page that
// is not the turret's) is refused: the browser's remembered credentials must
// not let a foreign page drive the turret.
// Callbacks run in the async_tcp task: they only read cached values or queue
// command lines for loop() (Actions::Enqueue).
class TurretWebServer {
public:
  TurretWebServer();
  void Initialize(Settings &settings, Actions &actions, Station &station);
  // GET /api/screen: the debug screen as JSON (ui/DebugUi). Set before Initialize.
  void SetScreenProvider(std::function<String()> provider) { screenProvider = provider; }
  AsyncWebServer webServer;

  // Login in use (WebUser / WebPassword read at boot, factory values if invalid).
  const char *GetUsername() const { return username; }
  const char *GetPassword() const { return password; }
  // Cross-site request forgery guard: true without an Origin header (curl) or
  // with the page's own origin. Also used by the /update upload (web/Ota.cpp),
  // whose body arrives before the middlewares run.
  static bool OriginAllowed(AsyncWebServerRequest *request);

private:
  Settings *settings;
  Actions *actions;
  Station *station;
  std::function<String()> screenProvider;
  AsyncAuthenticationMiddleware auth;
  // Copies taken at boot: a new login applies at the next boot.
  char username[SETTING_STRING_MAX];
  char password[SETTING_STRING_MAX];
  // Scenario upload only. Voice files use request-local storage.
  File uploadFile;
  bool uploadOk = false;
  String uploadError;
};
