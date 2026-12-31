"""Turret2 web page test bench, without the board.

Serves src/web/page/index.html and simulates the firmware API (web/TurretWebServer.cpp,
control/Actions.cpp) with plausible, moving values. The settings are read from
src/settings/Settings.cpp so that the page shows the real list.

    python tools/mock_server.py [port]      (default 8080, run from Turret_firmware/)
    open http://localhost:8080  -  user "Admin", password "1234" (WebUser / WebPassword;
    like the firmware, a new login applies at the next boot: "reboot" in the console)

Simulation commands that do not exist on the turret (type them in Tests > console):
    sim fault on|off     PWR_FLT low / high
    sim radar on|off     radar frames or silence
    sim imu on|off       IMU present or missing
    sim crash on|off     fake core dump and previous-run log
    sim debug on|off     debug mode (SW1): menu on the screen, or status page (default on)
    sim oled on|off      OLED plugged in or not

The debug menu (Tests > Debug screen) walks through the real tree of
src/ui/MenuTree.h (tools/mock_menu.py).
"""
import base64
from email import policy
from email.parser import BytesParser
import json
import math
import os
import re
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs

import mock_menu

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PAGE = os.path.join(ROOT, "src", "web", "page", "index.html")
SETTINGS_CPP = os.path.join(ROOT, "src", "settings", "Settings.cpp")
SECRET_KEYS = ("ApPassword", "StaPassword", "WebPassword")
VOICES = {"activate": 8, "collision": 5, "shutdown": 8, "pickup": 10, "retire": 7, "search": 10, "tipped": 6,
          "alarm": 1}
SERVO_NAMES = ["rotz", "rotx", "gunl", "gunr", "wingl", "wingr"]
FAULT_NAMES = {1: "brownout / reboot loop", 2: "eFuse", 3: "IMU missing", 4: "radar silent", 5: "Hall", 6: "LittleFS"}

lock = threading.RLock()  # re-entrant: status() may log
start = time.time()
log_lines = []


def log(text):
    with lock:
        for line in str(text).splitlines() or [""]:
            log_lines.append(line)
        del log_lines[:-200]
    print(text)


def parse_settings():
    """Rows of the Settings constructor: {"Key", "Label", "Group", SettingType::X, ...}."""
    with open(SETTINGS_CPP, encoding="utf-8") as file:
        source = file.read()
    rows = []
    pattern = re.compile(r'\{"(\w+)",\s*"([^"]*)",\s*"([^"]+)",\s*SettingType::(\w+),\s*([^{}]*?)\}')
    for key, label, group, kind, rest in pattern.findall(source):
        values = [v.strip() for v in rest.split(",")]
        entry = {"key": key, "label": label, "group": group, "type": kind.lower().replace("str", "string")}

        def num(text):
            return int(re.sub(r"\(\w+\)", "", text))

        if kind == "Str":
            entry["default"] = values[0].strip('"')
        elif kind == "Bool":
            entry["default"] = values[0] == "true"
        else:
            entry["default"] = num(values[0])
            entry["min"] = num(values[1])
            entry["max"] = num(values[2])
            if len(values) > 3:  # a choice: "A|B|C" names the values 0..n-1
                entry["options"] = values[3].strip('"').split("|")
        entry["value"] = entry["default"]
        entry["reboot"] = group == "WiFi"
        if key in SECRET_KEYS:
            entry["secret"] = True
        rows.append(entry)
    return rows


settings = parse_settings()
state = {
    "state": "Idle", "pwrFlt": False, "radar": True, "imu": True, "muted": False, "gain": 9,
    "wingPos": 0.0, "wingTarget": 0.0, "servos": {n: None for n in SERVO_NAMES}, "powerFaults": 0,
    "wifiOn": True, "joinAt": None, "timeSet": False, "scanUntil": 0, "crash": False,
    "debug": True, "fullPower": False, "oled": True, "selftest": "", "cycles": 0,
    "sleep": "awake",
    "simTarget": None, "script": None, "scriptLine": 0, "updateResult": "", "updateAvailable": False,
    "history": [], "faults": [], "voices": {}, "profiles": {}, "friendUntil": 0, "scripts": {}, "servoMoves": [120, 95, 300, 298, 1500, 1480],
    "servoSeconds": [3600, 2900, 400, 410, 7200, 7300],
    # Dart cannon: leftTop, leftBottom, rightTop, rightBottom loaded; shot in progress until (left, right).
    "darts": {"leftTop": True, "leftBottom": True, "rightTop": True, "rightBottom": False}, "dartsFired": 7,
    "firingUntil": [0.0, 0.0],
    # Mood (control/Character): gauges, gesture under way (name, end time), the eye looking at.
    "mood": {"energy": 70, "annoyance": 20, "curiosity": 45, "trust": 60}, "gesture": None, "gestureUntil": 0.0,
    "eyeLook": None, "eyeLookUntil": 0.0, "eyeLed": None, "movesHour": 0,
}

# The mood, as logic/MoodLogic.h and logic/GestureLogic.h (names, resting levels; gesture length in s, moves).
MOOD_PROFILES = {"off": (70, 20, 40, 60), "normal": (70, 20, 45, 60), "grumpy": (60, 45, 25, 35),
                 "curious": (75, 15, 75, 60), "sleepy": (30, 20, 25, 70), "diva": (80, 25, 50, 55),
                 "nervous": (75, 35, 60, 25)}
GESTURES = {"hesitate": (5.6, True), "hesitate-fire": (4.2, True), "suspicious": (4.6, True), "sulk": (5.3, True),
            "glance": (2.6, True), "peek": (2.8, True), "stretch": (2.3, True), "nap": (5.9, False),
            "impatience": (1.1, True), "fake-alarm": (2.2, True), "pride": (2.6, True), "bow": (1.7, True),
            "panic": (1.4, False)}


def mood_profile():
    return list(MOOD_PROFILES)[int(setting("MoodProfile")["value"])]


def eye_levels(x, y, pupil, top, reverse, centre_percent=25):
    """The nine LED levels of the pupil eye, as logic::RenderEye (squint and lid left out)."""
    m = math.hypot(x, y)
    if m > 1:
        x, y, m = x / m, y / m, 1.0
    edge = min(1.0, m * 2)
    phi = math.atan2(x, y)
    wide = pupil / 255
    sharp = 3 + (1 - wide) * 17
    iris = 0.02 + 0.06 * wide

    def gamma(v):
        return round(max(0.0, min(1.0, v)) ** 2.2 * 255)

    out = []
    for k in range(8):
        slot = ((top - k) if reverse else (k - top)) % 8
        c = math.cos(slot * math.pi / 4 - phi)
        lobe = c ** sharp if c > 0 else 0
        out.append(gamma(iris + edge * lobe))
    out.append(gamma(centre_percent / 100 * (1 - edge) * (0.6 + 0.4 * wide)))
    return out


def mood_status():
    now = time.time()
    if state["gesture"] and now >= state["gestureUntil"]:
        state["gesture"] = None
        if state["state"] == "Gesture":
            state["state"] = "Manual"
    if state["eyeLook"] is not None and now >= state["eyeLookUntil"]:
        state["eyeLook"] = state["eyeLed"] = None
    targets = radar_targets(1 if state["simTarget"] else 0)
    if state["eyeLook"] is not None:
        x, y = state["eyeLook"]
    elif targets and targets[0]["y"] > 0:
        x = max(-1.0, min(1.0, math.degrees(math.atan2(targets[0]["x"], targets[0]["y"])) / 40))
        y = 0.0
    else:  # wandering: a new point every 1.5 s or so
        slot = int(now / 1.5)
        x, y = math.sin(slot * 2.39) * 0.5, math.cos(slot * 1.7) * 0.3
    mood = state["mood"]
    pupil = 40 if state["eyeLook"] is not None else max(20, 150 - mood["curiosity"])
    levels = eye_levels(x, y, pupil, int(setting("EyeTopLed")["value"]), setting("EyeReverse")["value"] is True,
                        int(setting("EyeCentre")["value"]))
    style = int(setting("EyeStyle")["value"])
    colours = eye_colours(levels, style, eye_palette(mood), min(1.0, math.hypot(x, y) * 2), x)
    if style == 5:
        colours = blink_colours(mood, 0.6 if targets else 0.0)
    if state["eyeLed"] is not None:
        colours = [(255, 255, 255) if i == state["eyeLed"] else (0, 0, 0) for i in range(9)]
    return {"profile": mood_profile(), **mood, "gesture": state["gesture"] or "", "face": mood_face(mood),
            "moves": setting("MoodMoves")["value"] is True, "movesHour": state["movesHour"],
            "pupil": int(setting("LedEffect")["value"]) == 3, "gaze": [round(x, 2), round(y, 2)],
            "eye": [max(c) for c in colours], "eyeRgb": ["%02x%02x%02x" % c for c in colours], "style": style,
            "ringTop": int(setting("EyeTopLed")["value"]), "ringReverse": setting("EyeReverse")["value"] is True}


def eye_palette(mood):
    """(iris, pupil, iris level) as Character::Palette, for the mood only (Idle)."""
    if state["state"] == "Searching":
        return (60, 90, 255), (230, 240, 255), 110
    if mood["annoyance"] >= 60:
        return (255, 0, 0), (255, 150, 40), 140
    if mood["energy"] < 30:
        return (90, 0, 170), (255, 120, 220), 90
    if mood["curiosity"] >= 65:
        return (255, 90, 0), (255, 230, 170), 120
    if mood["trust"] < 25:
        return (255, 40, 0), (255, 255, 120), 120
    return (200, 0, 0), (255, 150, 60), 120


def eye_colours(levels, style, palette, edge, gaze_x=0.0):
    """The nine colours as logic::RenderEyeRgb (no lids): levels are the pupil weights 0..255."""
    iris_rgb, pupil_rgb, iris_level = palette
    iris = (iris_level / 255) ** 2.2
    out = []
    for k, level in enumerate(levels):
        w, centre = level / 255, k == 8
        ring = 0.5 if centre else 1.0
        if style == 0:
            weights = (0.0, w)
        elif style == 1:
            weights = (iris * ring * (1 - w), w)
        elif style == 2:
            weights = (iris * 0.6 * edge if centre else iris * (1 - 0.95 * min(1.0, w * 1.5)), 0.0)
        elif style == 4:  # the centre pupil, to the left / right LED (here: side by strip index 2 / 6)
            p = max(-1.0, min(1.0, gaze_x / 0.6))
            wh = (1 - abs(p)) * (int(setting("EyeCentre")["value"]) / 100) ** 2.2 if centre else max(0.0, p) if k == 2 else max(0.0, -p) if k == 6 else 0.0
            weights = (0.0 if centre else iris * (1 - wh), wh)
        else:
            weights = (iris * ring, 0.0)
        out.append(tuple(min(255, int(a * weights[0] + b * weights[1])) for a, b in zip(iris_rgb, pupil_rgb)))
    return out


def blink_colours(mood, alert):
    """EyeStyle Blink as logic::RenderEyeRgb (no lids): the centre red, the ring in the mood colour, red on alert."""
    if state["state"] == "Searching":
        ring, level = (60, 90, 255), 120
    elif mood["annoyance"] >= 60:
        ring, level = (255, 70, 0), 120
    elif mood["energy"] < 30:
        ring, level = (90, 0, 170), 90
    elif mood["curiosity"] >= 65:
        ring, level = (255, 130, 0), 120
    elif mood["trust"] < 25:
        ring, level = (255, 210, 0), 120
    else:
        ring, level = (255, 220, 180), 120
    red = min(1.0, alert * 4)
    out = []
    for k in range(9):
        calm = int(setting("EyeCentre")["value"]) / 100 if k == 8 else level / 255
        lit = (calm + (1 - calm) * alert) ** 2.2
        rgb = (255, 0, 0) if k == 8 else tuple(c * (1 - red) + r * red for c, r in zip(ring, (255, 0, 0)))
        out.append(tuple(min(255, int(c * lit)) for c in rgb))
    return out


def mood_command(cmd, args):
    arg = " ".join(args)
    if cmd == "mood":
        if arg == "reset" or arg in MOOD_PROFILES:
            if arg in MOOD_PROFILES:
                setting("MoodProfile")["value"] = list(MOOD_PROFILES).index(arg)
            e, a, c, t = MOOD_PROFILES[mood_profile()]
            state["mood"] = {"energy": e, "annoyance": a, "curiosity": c, "trust": t}
            return f"MoodProfile = {mood_profile()} (saved; the gauges start again from its levels)" if arg != "reset" \
                else "mood reset"
        if arg:
            return "usage: mood [reset | off|normal|grumpy|curious|sleepy|diva|nervous]"
        m = state["mood"]
        return (f"mood {mood_profile()}: energy {m['energy']}, annoyance {m['annoyance']}, curiosity {m['curiosity']}, "
                f"trust {m['trust']}; gesture {state['gesture'] or 'none'}")
    if cmd == "gesture":
        if not arg:
            return "gestures (* = moves the wings or the head): " + " ".join(
                n + ("*" if moves else "") for n, (_, moves) in GESTURES.items())
        if arg not in GESTURES:
            return f'unknown gesture "{arg}" (gesture: the list)'
        length, moves = GESTURES[arg]
        if moves and state["debug"] and not state["fullPower"]:
            return "refused: this gesture moves several servos (power full first)"
        state["gesture"], state["gestureUntil"], state["state"] = arg, time.time() + length, "Gesture"
        if moves:
            state["movesHour"] += 1
            state["mood"]["energy"] = max(0, state["mood"]["energy"] - 2)
        if arg in ("hesitate", "suspicious", "sulk"):
            state["mood"]["annoyance"] = min(100, state["mood"]["annoyance"] + 16)
        return f"gesture {arg} (then Manual; resume to go back to Idle)"
    if cmd == "eye":
        if not args:
            return mood_command("mood", [])
        if args[0] == "off":
            state["eyeLook"] = state["eyeLed"] = None
            return "eye: back to its own life"
        if args[0] == "lid" and len(args) == 2 and args[1].isdigit() and int(args[1]) <= 100:
            return f"eye: lid {args[1]} % down for 20 s"
        if args[0] == "style" and len(args) == 2 and args[1] in ("0", "1", "2", "3", "4", "5"):
            setting("EyeStyle")["value"] = int(args[1])
            return f"EyeStyle = {args[1]} (saved)"
        if args[0] == "led" and len(args) == 2 and args[1].isdigit() and int(args[1]) <= 8:
            state["eyeLook"], state["eyeLed"], state["eyeLookUntil"] = (0, 0), int(args[1]), time.time() + 20
            return f"eye: LED {args[1]} alone for 20 s"
        if args[0] == "look" and len(args) >= 2:
            x = max(-100, min(100, int(args[1]))) / 100
            y = max(-100, min(100, int(args[2]))) / 100 if len(args) > 2 else 0.0
            state["eyeLook"], state["eyeLed"], state["eyeLookUntil"] = (x, y), None, time.time() + 20
            return f"eye: looking at {x:.2f} {y:.2f} for 20 s"
        return "usage: eye [look <x> <y> | led <0..8> | off]"
    return None


def setting(key):
    return next(s for s in settings if s["key"] == key)


def password():
    """Access point (WiFi) password."""
    return setting("ApPassword")["value"] or "stillalive"


def read_login():
    """Web page login as the firmware takes it at boot (TurretWebServer::Initialize)."""
    user = setting("WebUser")["value"]
    pw = setting("WebPassword")["value"]
    if not user or ":" in user:
        user = "Admin"
    if len(pw) < 4:
        pw = "1234"
    return user, pw


login = read_login()


FAKE_NETWORKS = [
    {"ssid": "Livebox-3F2A", "rssi": -52, "secure": True},
    {"ssid": "Freebox-Maison", "rssi": -67, "secure": True},
    {"ssid": "Voisins", "rssi": -81, "secure": True},
    {"ssid": "Cafe gratuit", "rssi": -85, "secure": False},
]


def menu_value(key):
    if not key or key.startswith("@"):
        return 90
    return int(setting(key)["value"])


def menu_info(page, line, french):
    """Fake but plausible lines for the information pages of the debug menu."""
    pages = {
        "PageState": [("État: " if french else "State: ") + state["state"],
                      ("Défauts: aucun" if french else "Faults: none"),
                      ("Durée: " if french else "Up: ") + "0 h %02d min %02d" % divmod(int(time.time() - start), 60),
                      "mock"],
        "PagePower": ["PWR_FLT: " + ("BAS" if state["pwrFlt"] else "ok"), "eFuse:%d brownout:0" % state["powerFaults"],
                      ("Boucles:1 alim " if french else "Loops:1 supply ") + ("3 A" if state["fullPower"] else "PC"),
                      "Reset: POWERON"],
        "PageRadar": ["Radar: " + (("vivant" if french else "alive") if state["radar"] else ("muet" if french else "silent")) + ", 1",
                      "1: x-120 y1500 ZONE", "2: -", "3: -"],
        "PageImu": ["x0.1 y-9.8 z0.4", ("Axe: -Y  régl: " if french else "Axis: -Y  set: ") + str(setting("ImuUpAxis")["value"]),
                    ("Debout: oui" if french else "Upright: yes"), "Temp: 31.5 C"],
        "PageHall": [("G: " if french else "L: ") + str(hall("L")), "[" + "#" * (hall("L") * 15 // 4095) + "]",
                     ("D: " if french else "R: ") + str(hall("R")), "[" + "#" * (hall("R") * 15 // 4095) + "]"],
        "PageServos": ["rotz:---- rotx:----", "gunl:---- gunr:----", "wngl:---- wngr:----",
                       ("Alim 3 A: tous" if state["fullPower"] else "Alim PC: 1 servo") if french
                       else ("3 A supply: all" if state["fullPower"] else "PC supply: 1 servo")],
        "PageAudio": ["Gain: %d dB" % state["gain"], "Volume: %s %%" % setting("Volume")["value"],
                      ("Muet: " if french else "Muted: ") + str(state["muted"]), ("Lecture: non" if french else "Playing: no")],
        "PageWifiAp": [setting("ApSsid")["value"], "Mot de passe :" if french else "Password:", password(),
                       "192.168.4.1  1 cli."],
        "PageWifiHome": ([setting("StaSsid")["value"],
                          ("Connecté" if french else "Connected") if sta_connected() else ("Connexion..." if french else "Connecting..."),
                          "192.168.1.42 -58" if sta_connected() else "", "portal-turret.local" if sta_connected() else ""]
                         if setting("StaSsid")["value"] else
                         ["Non réglé" if french else "Not set", "(par la page web)" if french else "(from the web page)", "", ""]),
        "PageWifiScan": (["Scan en cours..." if french else "Scanning...", "", "", ""] if time.time() < state["scanUntil"]
                         else ["%.16s %d" % (n["ssid"], n["rssi"]) for n in FAKE_NETWORKS[:4]] if state["scanUntil"]
                         else ["Aucun (Scanner)" if french else "None (Scan networks)", "", "", ""]),
        "PageTime": ([time.strftime("%Y-%m-%d"), time.strftime("%H:%M:%S"), "NTP: " + ("oui" if french else "yes")]
                     if state["timeSet"] else
                     ["Heure non réglée" if french else "Time not set", "(réseau maison)" if french else "(home network)",
                      "NTP: " + ("non" if french else "no")]) + [str(setting("Timezone")["value"])[:21]],
        "PageNetwork": ["AP: " + setting("ApSsid")["value"], "Clients: 1",
                        "192.168.1.42 -58" if sta_connected() else ("Maison: non réglé" if french else "Home: not set"),
                        time.strftime("%m-%d %H:%M:%S")],
    }
    pages["PageRadarView"] = pages["PageRadar"]
    for side, key in (("L", "PageHallGraphLeft"), ("R", "PageHallGraphRight")):
        pages[key] = [str(hall(side)), "[" + "#" * (hall(side) * 15 // 4095) + "]",
                      ("ouvert: " if french else "open: ") + str(setting("HallOpen" + side)["value"]),
                      ("fermé: " if french else "closed: ") + str(setting("HallClose" + side)["value"])]
    pages["PageQrWifi"] = ["(QR code)", setting("ApSsid")["value"][:10], "Turn:page", ""]
    pages["PageQrWeb"] = ["(QR code)", "192.168.1.42" if sta_connected() else "192.168.4.1", "Turn:page", ""]
    pages["PageMood"] = mood_lines(french, with_title=False)[:4]
    pages["PageLog"] = ([l[:40] for l in log_lines[-4:]] + [""] * 4)[:4]
    pages["PageCrash"] = (["Coredump: 24576 " + ("o" if french else "B"), "task loopTask, PC 0x4", "2012345, backtrace 0x", "42012345 0x42009876"]
                          if state["crash"] else
                          ["Pas de coredump" if french else "No core dump",
                           ("Journal précédent: non" if french else "Previous log: no"), "", ""])
    pages["PageStats"] = [("Démarrages: 12" if french else "Boots: 12"), "Cycles: 345 (+%d)" % state["cycles"],
                          ("Cibles vues: 7" if french else "Targets seen: 7"),
                          ("Dernier tir: aucun" if french else "Last cycle: none")]
    if not state["selftest"]:
        pages["PageSelfTest"] = ["Pas encore lancé" if french else "Not run yet", "", "", ""]
    else:
        pages["PageSelfTest"] = ["10 OK 1 %s 2 %s" % (("ECH", "voir") if french else ("FAIL", "CHK")),
                                 "trames radar" if french else "radar frames", "", ""]
    return pages.get(page, [""] * 4)[line]


def sta_connected():
    """Joins 3 s after "wifi join" if the network exists and the password is
    "password123" (or the network is open)."""
    ssid = setting("StaSsid")["value"]
    if not ssid or state["joinAt"] is None or time.time() - state["joinAt"] < 3:
        return False
    network = next((n for n in FAKE_NETWORKS if n["ssid"] == ssid), None)
    ok = network is not None and (not network["secure"] or setting("StaPassword")["value"] == "password123")
    if ok and not state["timeSet"]:
        state["timeSet"] = True
        log(f'WiFi: connected to "{ssid}", IP 192.168.1.42\nWiFi: http://portal-turret.local\nTime: '
            + time.strftime("%Y-%m-%d %H:%M:%S") + " (NTP)")
    return ok


def hall(side):
    """Closed ~1200, open ~2900, with noise; the right sensor is a bit different."""
    base = 1200 if side == "L" else 1150
    span = 1700 if side == "L" else 1800
    return int(base + span * state["wingPos"] + 25 * math.sin(time.time() * 3 + (0 if side == "L" else 1)))


def simulate():
    while True:
        time.sleep(0.05)
        with lock:
            pos, target = state["wingPos"], state["wingTarget"]
            if abs(target - pos) > 0.01:
                state["wingPos"] = pos + max(-0.04, min(0.04, target - pos))
                state["servos"]["wingl"] = 1975 if target > pos else 1025
                state["servos"]["wingr"] = 1025 if target > pos else 1975
            else:
                state["servos"]["wingl"] = state["servos"]["wingr"] = None


def page_texts():
    with open(os.path.join(ROOT, "src", "web", "PageText.h"), encoding="utf-8") as file:
        text = file.read()
    french = int(setting("Language")["value"]) == 1
    # A text may be several adjacent literals ("..." "..."), as clang-format breaks long lines.
    literal = r'(?:"(?:[^"\\]|\\.)*"\s*)+'
    rows = re.findall(r'\{"([^"]+)",\s*(' + literal + r'),\s*(' + literal + r')\}', text, re.S)
    join = lambda group: "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', group))
    return {key: join(fr if french else en) for key, en, fr in rows}


def meta():
    """GET /api/meta (Actions::MetaJson): the lists of the page, read from the sources."""
    audio_cpp = open(os.path.join(ROOT, "src", "audio", "Audio.cpp"), encoding="utf-8").read()
    voices = re.findall(r'"(\w+)"', re.search(r"VOICE_NAMES\[[^\]]*\] = \{(.*?)\};", audio_cpp, re.S).group(1))
    gantry_cpp = open(os.path.join(ROOT, "src", "motion", "Gantry.cpp"), encoding="utf-8").read()
    aliases = re.findall(r'"(\w+)"', re.search(r"aliases\[CHANNEL_COUNT\] = \{(.*?)\};", gantry_cpp, re.S).group(1))
    names = ["rotate Z", "rotate X", "gun left", "gun right", "wing left", "wing right"]
    return {
        "lang": "en",
        "faults": {"1": "Reboot loop", "2": "eFuse fault", "3": "IMU missing", "4": "Radar silent",
                   "5": "Hall inconsistent", "6": "LittleFS missing"},
        "axes": ["off", "+X", "-X", "+Y", "-Y", "+Z", "-Z"],
        "voices": voices,
        "servos": [{"alias": a, "name": n} for a, n in zip(aliases, names)],
        "categories": ["Status", "Settings", "Mechanics", "Lights", "Audio", "Network", "Debug", "System", "Lab"],
        # web/PageText.h, in the language of the Language setting (1 = French).
        "text": page_texts(),
        "board": "Turret2 v0.1 (mock)", "version": "mock",
    }


def radar_targets(count):
    """Plausible moving targets for the radar views (the simulated one first)."""
    if state["simTarget"]:
        x, y = state["simTarget"]
        return [{"x": x, "y": y, "speed": 0, "inZone": abs(x) < y}]
    t = time.time()
    rows = []
    for i in range(count):
        x = int(1500 * math.sin(t / (4 + i)))
        y = 1500 + 1200 * i + int(400 * math.cos(t / 3))
        rows.append({"x": x, "y": y, "speed": int(30 * math.cos(t / 2)), "inZone": i == 0})
    return rows


def status():
    uptime = int((time.time() - start) * 1000)
    faults = []
    if state["pwrFlt"]:
        faults.append(2)
    if not state["imu"]:
        faults.append(3)
    if not state["radar"]:
        faults.append(4)
    axis = setting("ImuUpAxis")["value"]
    targets = 1 if state["simTarget"] else int(time.time() / 7) % 3 if state["radar"] else 0
    return {
        "version": "mock " + time.strftime("%b %d %Y"),
        "uptimeMs": uptime,
        "state": state["state"],
        "resetReason": "POWERON (power-up or RESET button)",
        "bootLoopCount": 1, "brownouts": 0, "powerFaults": state["powerFaults"],
        "pwrFlt": state["pwrFlt"], "benchMode": False, "reducedMode": False,
        "faults": faults,
        "radar": {"alive": state["radar"] or state["simTarget"] is not None, "targets": targets,
                  "simulated": state["simTarget"] is not None,
                  "list": radar_targets(targets),
                  "bytes": 123456 if state["radar"] else 0,
                  "frames": 4115 if state["radar"] else 0, "badFrames": 0},
        "imu": {"available": state["imu"], "gravity": [0.12, -9.78, 0.35] if state["imu"] else [0, 0, 0],
                "dominantAxis": 4 if state["imu"] else 0, "upright": state["imu"] and axis == 4,
                "temperature": 31.5},
        "hall": {"left": hall("L"), "right": hall("R"), "fault": False, "powered": True},
        "wings": {"leftOpen": state["wingPos"] > 0.9, "rightOpen": state["wingPos"] > 0.9,
                  "moving": abs(state["wingTarget"] - state["wingPos"]) > 0.01},
        "mood": mood_status(),
        "darts": {"enabled": int(setting("GunType")["value"]) == 1, "loaded": dict(state["darts"]),
                  "firing": [time.time() < t for t in state["firingUntil"]], "fired": state["dartsFired"]},
        "servos": dict(state["servos"]),
        "amp": {"gainDb": state["gain"], "running": not state["muted"], "muted": state["muted"]},
        "wifi": {"on": state["wifiOn"], "ssid": setting("ApSsid")["value"], "clients": 1,
                 "defaultPassword": password() == "stillalive",
                 "defaultWebPassword": setting("WebPassword")["value"] == "1234",
                 "friendLeftS": max(0, int(state["friendUntil"] - time.time())),
                 "sta": {"enabled": bool(setting("StaSsid")["value"]),
                         "connected": sta_connected(),
                         "ssid": setting("StaSsid")["value"],
                         "ip": "192.168.1.42" if sta_connected() else "",
                         "rssi": -58}},
        "time": time.strftime("%Y-%m-%d %H:%M:%S") if state["timeSet"] else "",
        "crash": {"previousLog": state["crash"], "coredump": 24576 if state["crash"] else 0,
                  "summary": "task loopTask, PC 0x42012345, backtrace 0x42012345 0x42009876 0x4200abcd"
                  if state["crash"] else ""},
        "stats": {"cycles10Min": len([h for h in state["history"] if time.time() - h["at"] < 600]),
                  "servoMoves": state["servoMoves"], "servoSeconds": state["servoSeconds"],
                  "servoWarnHours": int(setting("ServoWarnHours")["value"]),
                  "boots": 12, "cycles": 345 + state["cycles"], "sessionCycles": state["cycles"],
                  "sessionTargets": 7, "lastCycleAgoS": None},
        "script": {"running": state["script"] is not None, "line": state["scriptLine"]},
        "update": {"available": state["updateAvailable"], "result": state["updateResult"]},
        "selfTest": {"run": bool(state["selftest"]), "running": False,
                     "summary": state["selftest"].split("\n")[0] if state["selftest"] else ""},
        "freeHeap": 181234,
        # Lot F2.6 (control/Sleep::StatusJson); the simulated turret is a v0.1: no deep sleep.
        "sleep": {"level": state["sleep"], "mode": int(setting("SleepMode")["value"]), "idleS": 42,
                  "nextS": -1 if state["sleep"] != "awake" else 558, "deepAllowed": False,
                  "night": False, "patrol": False},
    }


def set_value(key, text):
    entry = next((s for s in settings if s["key"].lower() == key.lower()), None)
    if entry is None:
        return f'unknown key "{key}"'
    if entry["type"] == "string":
        if key == "ApPassword" and not 8 <= len(text) <= 63:
            return "refused: ApPassword"
        if key == "StaPassword" and text and not 8 <= len(text) <= 63:
            return "refused: StaPassword"
        if key == "WebPassword" and not 4 <= len(text) <= 63:
            return "refused: WebPassword"
        if key == "WebUser" and (not 1 <= len(text) <= 32 or ":" in text):
            return "refused: WebUser"
        entry["value"] = text[:63]
    elif entry["type"] == "bool":
        entry["value"] = text.lower() in ("true", "on", "1")
    elif "options" in entry:  # a choice: its name (any case) or its number, nothing else
        names = [o.lower() for o in entry["options"]]
        if text.lower() in names:
            value = names.index(text.lower())
        else:
            try:
                value = int(text)
            except ValueError:
                return f"refused: {entry['key']}"
        entry["value"] = max(entry["min"], min(entry["max"], value))
    else:
        try:
            value = float(text) if entry["type"] == "float" else int(float(text))
        except ValueError:
            value = 0
        entry["value"] = max(entry["min"], min(entry["max"], value))
    shown = "********" if entry.get("secret") else entry["value"]
    return f'{entry["key"]} = {shown}' + (" (applied at the next boot)" if entry["reboot"] else "")


VOICE_FOLDERS = {"activate": "/01_activate", "collision": "/02_collision", "shutdown": "/04_shutdown",
                 "pickup": "/05_pickup", "retire": "/06_retire", "search": "/07_search", "tipped": "/08_tipped",
                 "alarm": "/09"}


def voice_part(content_type, body):
    """Extract a single MP3 from multipart data and check its first frame."""
    headers = f"Content-Type: {content_type}\r\n\r\n".encode()
    message = BytesParser(policy=policy.default).parsebytes(headers + body)
    parts = list(message.iter_parts())
    if message.defects or len(parts) != 1 or not parts[0].get_filename():
        raise ValueError("expected a single file")
    name = parts[0].get_filename()
    if not name.lower().endswith(".mp3") or len(name) <= 4 or any(s in name for s in ("..", "/", "\\")):
        raise ValueError("invalid MP3 name")
    data = parts[0].get_payload(decode=True) or b""
    frame = data
    if frame.startswith(b"ID3") and len(frame) >= 10:
        size = 0
        for byte in frame[6:10]:
            if byte > 127:
                raise ValueError("invalid ID3 size")
            size = (size << 7) | byte
        frame = frame[10 + size + (10 if frame[5] & 16 else 0):]
    if (len(frame) < 10 or frame[0] != 255 or frame[1] & 0xe6 != 0xe2
            or frame[1] & 0x18 == 8 or frame[2] >> 4 in (0, 15) or frame[2] & 12):
        raise ValueError("expected an MP3 at 11025, 22050 or 44100 Hz")
    return name, data


def voices():
    """GET /api/voices: the MP3 files of data/<folder> (what LittleFS would hold), plus the uploaded ones."""
    folders = []
    used = 0
    for voice, folder in VOICE_FOLDERS.items():
        path = os.path.join(ROOT, "data", folder.strip("/"))
        files = []
        if os.path.isdir(path):
            for name in sorted(os.listdir(path)):
                if name.lower().endswith(".mp3") and name not in state["voices"].get(folder, {}):
                    size = os.path.getsize(os.path.join(path, name))
                    files.append({"name": name, "size": size})
                    used += size
        for name, audio in state["voices"].get(folder, {}).items():
            size = len(audio)
            files.append({"name": name, "size": size})
            used += size
        folders.append({"voice": voice, "folder": folder, "files": files})
    return {"folders": folders, "used": used, "total": 1507328}


def scripts():
    """Names of the scenario files of data/scripts (what LittleFS would hold), plus the uploaded ones."""
    folder = os.path.join(ROOT, "data", "scripts")
    names = [n[:-4] for n in os.listdir(folder) if n.endswith(".txt")] if os.path.isdir(folder) else []
    return sorted(set(names) | set(state["scripts"]))


def script_text(name):
    if name in state["scripts"]:
        return state["scripts"][name]
    path = os.path.join(ROOT, "data", "scripts", name + ".txt")
    return open(path, encoding="utf-8").read() if os.path.isfile(path) else None


def execute(line):
    global login
    words = line.split()
    if not words:
        return ""
    cmd, args = words[0].lower(), words[1:]
    arg = " ".join(args)
    if cmd == "sim" and len(args) == 2:
        on = args[1] == "on"
        if args[0] == "fault":
            state["pwrFlt"] = on
            if on:
                state["powerFaults"] += 1
                state["faults"].append({"time": time.strftime("%Y-%m-%d %H:%M:%S"), "uptime": int(time.time() - start),
                                        "fault": 2, "name": "eFuse (PWR_FLT)"})
                state["state"] = "Fault"
                state["servos"] = {n: None for n in SERVO_NAMES}
                return "Fault: load shed (servos detached, amp muted, LEDs off)"
            state["state"] = "Idle"
            return "Fault: PWR_FLT high for 2 s, resuming"
        if args[0] in ("debug", "oled"):
            state[args[0]] = on
            return f"sim {args[0]} {'on' if on else 'off'}"
        if args[0] == "crash":
            state["crash"] = on
            return "sim crash " + ("on: core dump and previous log available" if on else "off")
        if args[0] in ("radar", "imu"):
            state[args[0]] = on
            return f"sim {args[0]} {'on' if on else 'off'}"
    if cmd == "radar":
        if args[:1] == ["sim"]:
            if args[1:2] == ["off"]:
                state["simTarget"] = None
                return "radar simulation off"
            if len(args) < 3:
                return "usage: radar sim <x mm> <y mm> [cm/s] | radar sim off"
            state["simTarget"] = (int(args[1]), int(args[2]))
            return f"radar: simulated target at x {args[1]}, y {args[2]} mm, 0 cm/s (a frame every 100 ms; radar sim off to stop)"
        if args[:1] == ["raw"]:
            return "radar raw dump on (5 s, see the log)\nradar raw: AA FF 03 00 " + "00 " * 24 + "55 CC"
        sim = "; SIMULATED target" if state["simTarget"] else ""
        return f"radar running, {'alive' if state['radar'] else 'SILENT'}; bytes 123456, frames 4115, bad 0{sim}; targets 1"
    if cmd == "friend":
        if arg == "off":
            state["friendUntil"] = 0
            return "friend mode off: targets are targets again"
        minutes = int(arg) if arg.isdigit() else int(setting("FriendMin")["value"])
        state["friendUntil"] = time.time() + minutes * 60
        return f"friend mode for {minutes} min: a target gets the greeting line instead of a cycle"
    if cmd == "profile":
        if not args:
            return "profiles on LittleFS: " + (json.dumps(sorted(state["profiles"])) if state["profiles"] else "none")
        what, name = args[0], args[1] if len(args) > 1 else ""
        if not re.fullmatch(r"[A-Za-z0-9_-]{1,24}", name):
            return "usage: profile save|load|delete <name> (letters, digits, - and _)"
        if what == "save":
            state["profiles"][name] = {s["key"]: s["value"] for s in settings if not s.get("secret")}
            return f"profile {name} saved"
        if what == "load":
            if name not in state["profiles"]:
                return f"profile: no /profiles/{name}.txt"
            for s in settings:
                if s["key"] in state["profiles"][name]:
                    s["value"] = state["profiles"][name][s["key"]]
            return f"profile {name} loaded: {len(state['profiles'][name])} settings applied, 0 refused; WiFi settings apply at the next boot"
        if what == "delete":
            return f"profile {name} deleted" if state["profiles"].pop(name, None) is not None else f"profile: no /profiles/{name}.txt"
    if cmd == "faults":
        active = " ".join(f"{n} ({FAULT_NAMES[n]})" for n in status()["faults"]) or "none"
        if not state["faults"]:
            return f"active: {active}\nno fault recorded yet (GET /api/faults)"
        return f"active: {active}\nrecorded (time, uptime s, fault, name), last ones:\n" + "".join(
            f"{f['time']},{f['uptime']},{f['fault']},{f['name']}\n" for f in state["faults"][-10:])
    if cmd == "history":
        lines = [f"  {int(time.time() - h['at'])} s ago: {h['mm']} mm, {h['deg']} deg" for h in reversed(state["history"][-10:])]
        return (f"cycles this session: {state['cycles']}, total {345 + state['cycles']}; history file "
                f"{len(state['history']) * 40} bytes (GET /api/history)\n" + ("\n".join(lines) if lines else "  none since boot"))
    if cmd == "wifi" and arg == "join" and setting("WebPassword")["value"] == "1234":
        return "refused: change the web password first (set WebPassword <4..63 chars>): on the home network anyone can reach the page"
    if cmd == "script":
        if args[:1] == ["stop"]:
            was = state["script"] is not None
            state["script"] = None
            return "script stopped" if was else "no script running"
        if args[:1] == ["run"]:
            name = args[1] if len(args) > 1 else ""
            if name not in scripts():
                return f"script: no /scripts/{name}.txt on LittleFS (pio run -t uploadfs)"
            state["script"], state["scriptLine"] = name, 1
            return f"script {name}: running (script stop to end it)"
        return "scripts on LittleFS: " + json.dumps(scripts())
    if cmd == "update":
        if args[:1] == ["now"]:
            if not state["updateAvailable"]:
                return 'refused: run "update check" first'
            return "Update: installing v9.9 (simulated), restarting"
        if sta_connected():
            state["updateAvailable"], state["updateResult"] = True, "update available: v9.9 (this firmware: mock; update now)"
        else:
            state["updateAvailable"], state["updateResult"] = False, "cannot check: home network not connected (StaSsid, wifi join)"
        return state["updateResult"]
    if cmd == "aim" and args[:1] == ["test"]:
        return "aim test: measuring, then turning 20 deg (result in the log)"
    if cmd == "cal" and args[:2] == ["hall", "auto"]:
        return f"cal hall auto {args[2] if len(args) > 2 else '?'}: opening until the value settles, then closing (result in the log)"
    if cmd == "help":
        return "Commands: status | scan | imu | hall | flt | get [key] | set <key> <value> | servo ... | wings open|close | ..."
    if cmd == "status":
        return json.dumps(status())
    if cmd == "scan":
        return "I2C scan: 0x6A\n1 device(s)" if state["imu"] else "I2C scan: no device\n0 device(s)"
    if cmd == "hall":
        return f"left {hall('L')}, right {hall('R')}"
    if cmd == "imu":
        return "gravity 0.12 -9.78 0.35 m/s2, dominant axis 4" if state["imu"] else "IMU not available"
    if cmd == "get":
        return "\n".join(f'{s["key"]} = {"********" if s.get("secret") else s["value"]}'
                         for s in settings if not arg or s["key"].lower() == arg.lower()) or f'unknown key "{arg}"'
    if cmd == "set" and len(args) >= 2:
        return set_value(args[0], " ".join(args[1:]))
    if cmd == "reset-settings":
        for s in settings:
            if not arg or s["group"] == arg:
                s["value"] = s["default"]
        return "settings reset" + (f" ({arg})" if arg else "")
    if cmd == "mute":
        state["muted"] = (arg == "on") if arg in ("on", "off") else not state["muted"]
        return "muted" if state["muted"] else "unmuted"
    if cmd == "gain" and args:
        g = int(args[0])
        state["gain"] = 9 if g <= 10 else 12 if g <= 13 else 15
        return f"gain {state['gain']} dB (not saved)"
    if cmd == "tone":
        return f"tone {args[0] if args else '?'} Hz, {args[1] if len(args) > 1 else 500} ms"
    if cmd == "voice" and arg == "rescan":
        return "voice lines rescanned"
    if cmd == "voice":
        if not arg:
            return ("voice lines " + ("on" if setting("Voices")["value"] else "off (set Voices true)") + ":"
                    + "".join(f" {name} {count}" for name, count in VOICES.items())
                    + "\nusage: voice <name> | voice stop")
        if arg == "stop":
            return "voice stopped"
        if arg.lower() not in VOICES:
            return f'unknown voice "{arg}" (voice lists them)'
        if not setting("Voices")["value"]:
            return "refused: voice lines are off (set Voices true)"
        folder = {"activate": "01_activate", "collision": "02_collision", "shutdown": "04_shutdown",
                  "pickup": "05_pickup", "retire": "06_retire", "search": "07_search", "tipped": "08_tipped",
                  "alarm": "09"}[arg.lower()]
        number = int(time.time() * 1000) % VOICES[arg.lower()] + 1
        return f"voice {arg.lower()}: /{folder}/{number:03d}.mp3"
    if cmd == "reboot":
        login = read_login()  # the login is read at boot, like the firmware
        return "rebooting"
    if cmd == "wifi" and arg == "scan":
        state["scanUntil"] = time.time() + 3
        return "scanning WiFi networks"
    if cmd == "wifi" and arg == "forget":
        setting("StaSsid")["value"] = ""
        setting("StaPassword")["value"] = ""
        state["joinAt"], state["timeSet"] = None, False
        return "home network forgotten"
    if cmd == "wifi" and arg == "join":
        state["joinAt"] = time.time()
        state["timeSet"] = False
        ssid = setting("StaSsid")["value"]
        return f'joining "{ssid}"' if ssid else "home network disabled (StaSsid empty)"
    if cmd == "wifi":
        return "access point on, clients: 1; home network: " + (
            "not configured" if not setting("StaSsid")["value"] else setting("StaSsid")["value"])
    if cmd == "selftest":
        if arg in ("", "quick"):
            active = "SKIP" if arg == "quick" else "OK"
            state["selftest"] = "\n".join([
                "10 OK 1 FAIL 2 CHECK 6 SKIP" if arg == "quick" else "16 OK 1 FAIL 2 CHECK 0 SKIP",
                "OK    flash 8 MB, no PSRAM", "OK    PWR_FLT high", "OK    IMU answers", "OK    gravity ~9.8",
                "FAIL  radar frames" if not state["radar"] else "OK    radar frames", "OK    Hall left", "OK    Hall right",
                "OK    LittleFS", "OK    OLED" if state["oled"] else "SKIP  OLED", "OK    WiFi access point", "OK    amplifier",
                ("SKIP" if arg == "quick" else "CHECK") + "  LEDs (look)", ("SKIP" if arg == "quick" else "CHECK") + "  sound (listen)",
            ] + [f"{active:<6}{n}" for n in ("servo rotate Z", "servo rotate X", "servo gun left", "servo gun right",
                                             "wing left", "wing right")])
            return state["selftest"].split("\n")[0]
        if arg == "report":
            return state["selftest"] or "no self-test run yet (selftest | selftest quick)"
        return "self-test stopped"
    if cmd == "sleep":
        if arg == "radar":
            state["sleep"] = "radar"
            return "radar sleep"
        if arg == "off":
            state["sleep"] = "awake"
            return "awake"
        if arg == "deep":
            return "refused: no deep sleep on Turret2 v0.1 (5 V not switched, IMU cannot wake it)"
        return json.dumps(status()["sleep"])
    if cmd == "stats":
        return "boots 12, cycles total 345, since boot: cycles %d, targets 7, last cycle none" % state["cycles"]
    if cmd == "key" and arg in ("a", "al", "b", "bl", "cw", "ccw", "push", "hold"):
        if state["debug"]:
            menu.key(arg)
        return ""
    if cmd == "power":
        if arg in ("full", "limited"):
            state["fullPower"] = arg == "full"
        return "debug mode: " + ("all servos allowed (3 A supply)" if state["fullPower"] else "one servo at a time (weak supply)")
    if cmd in ("wing", "gun") and len(args) == 2:
        if cmd == "wing":
            state["wingTarget"] = 1.0 if args[1] == "open" else 0.0
        return f"{cmd} {args[0]}: {args[1]}"
    if cmd in ("wings", "guns", "loadtest", "demo") and state["debug"] and not state["fullPower"]:
        return "refused: one servo at a time (power full first)"
    if cmd == "servos" and arg == "off":
        state["servos"] = {n: None for n in SERVO_NAMES}
        return "all servos released"
    if cmd == "shot":
        return "gunshot, 1 s"
    if cmd == "reload" and arg in ("", "left", "right"):
        for side in ("left", "right"):
            if arg in ("", side):
                state["darts"][side + "Top"] = state["darts"][side + "Bottom"] = True
        return darts_report()
    if cmd in ("mood", "gesture", "eye"):
        if cmd == "gesture" and arg and state["state"] == "Fault":
            return "refused: power fault"
        return mood_command(cmd, args)
    if cmd == "fire":
        return fire(args)
    if cmd == "cal":
        if arg == "imu":
            setting("ImuUpAxis")["value"] = 4
            return "ImuUpAxis = 4"
        if arg == "hall save":
            return "Hall saved: L R"
        if len(args) == 3 and args[0] == "hall":
            return f"{args[1]} {args[2]} = {hall('L' if args[1] == 'left' else 'R')}"
        return "usage: cal hall left|right open|closed | cal hall save | cal imu"
    if cmd == "coredump" and arg == "erase":
        state["crash"] = False
        return "core dump erased"
    if cmd == "time":
        return time.strftime("%Y-%m-%d %H:%M:%S") if state["timeSet"] else "time not set (no NTP yet)"
    if state["state"] == "Fault" and cmd in ("servo", "led", "wings", "guns", "trim", "demo"):
        return "refused: power fault"
    if cmd == "resume":
        state["state"] = "Idle"
        state["wingTarget"] = 0.0
        return "resuming (homing, then Idle)"
    if cmd == "demo":
        state["history"].append({"at": time.time(), "x": 300, "y": 2000, "mm": 2022, "deg": 8.5})
        return "demo cycle"
    state["state"] = "Manual"
    if cmd == "wings" and arg in ("open", "close"):
        state["wingTarget"] = 1.0 if arg == "open" else 0.0
        return "opening wings" if arg == "open" else "closing wings"
    if cmd == "guns" and arg in ("extend", "retract"):
        return "extending guns" if arg == "extend" else "retracting guns"
    if cmd == "servo" and len(args) == 2 and args[0] in SERVO_NAMES + [str(i) for i in range(6)]:
        name = SERVO_NAMES[int(args[0])] if args[0].isdigit() else args[0]
        if args[1] == "off":
            state["servos"][name] = None
            return f"{name} released"
        v = int(args[1])
        us = round(500 + v * 1900 / 180) if v <= 180 else v
        state["servos"][name] = us
        return f"{name} -> {us} us"
    if cmd == "led":
        if arg == "pattern bit":
            return "LED pattern: ring LED 1 = red 0x80, all else 0 (9th bit of 24 set, GRB order)"
        return "LED test off" if "off" in args else f"LED {arg}"
    if cmd == "sweep":
        return "sweep stopped" if arg == "stop" else f"sweep {arg} (simulated)"
    if cmd == "loadtest" and args:
        return f"load test: 6 servos, {args[0]} ms apart (simulated)"
    if cmd == "trim" and len(args) == 2:
        return f"wing {args[0]} at 1500 {args[1]} us for 2 s (not saved: set WingTrimL/R)"
    return f'unknown command "{cmd}" (help)'


def darts_report():
    labels = {"leftTop": "left top", "leftBottom": "left bottom", "rightTop": "right top", "rightBottom": "right bottom"}
    names = [labels[n] for n in labels if state["darts"][n]]
    kind = "darts" if int(setting("GunType")["value"]) == 1 else "barrels"
    return (f"darts (GunType {kind}): loaded " + (", ".join(names) or "none") +
            f" ({len(names)}/4), fired in all {state['dartsFired']}")


def fire(args):
    """fire [top|bottom|both [left|right|both] [force]], as control/ActionsHardware.cpp."""
    usage = "usage: fire [top|bottom|both [left|right|both] [force]]"
    if not args:
        return darts_report()
    what, side = args[0], args[1] if len(args) > 1 and args[1] != "force" else "both"
    force = "force" in args[1:]
    if what not in ("top", "bottom", "both") or side not in ("left", "right", "both"):
        return usage
    if int(setting("GunType")["value"]) != 1:
        return "refused: the guns are barrels (set GunType darts)"
    if state["state"] == "Fault":
        return "refused: power fault"
    if side == "both" and state["debug"] and not state["fullPower"]:
        return "refused: one servo at a time (power full first, or fire one wing)"
    if not force and state["wingPos"] < 0.9:
        closed = " left right" if side == "both" else " " + side
        return f"refused: wing{closed} not open (wings open first, or add force)"
    state["state"] = "Manual"
    hold = int(setting("GunFireMs")["value"]) / 1000 + 0.3
    for i, name in enumerate(("left", "right")):
        if side in (name, "both"):
            state["firingUntil"][i] = time.time() + hold
            for level in ("Top", "Bottom"):
                if what in (level.lower(), "both") and state["darts"][name + level]:
                    state["darts"][name + level] = False
                    state["dartsFired"] += 1
    return f"fire {what} {side}. " + darts_report()


def menu_execute(command):
    log(f"menu> {command}")
    answer = execute(command)
    log(answer)
    return answer


menu = mock_menu.MenuNav(mock_menu.parse_tree(), menu_execute, menu_value, menu_info)


def mood_face(mood):
    """logic::FaceOf, without the friend mode."""
    if mood["annoyance"] >= 60:
        return "angry"
    if mood["energy"] < 30:
        return "sleepy"
    if mood["curiosity"] >= 65:
        return "curious"
    return "nervous" if mood["trust"] < 25 else "calm"


FACE_FR = {"calm": "calme", "angry": "fâchée", "sleepy": "endormie", "curious": "curieuse", "nervous": "nerveuse",
           "friendly": "amicale"}


def mood_lines(french, with_title=True):
    """The text version of the mood page (logic::RenderMood)."""
    mood = state["mood"]
    labels = ("Énergie", "Agacement", "Curiosité", "Confiance") if french else ("Energy", "Annoyance", "Curiosity",
                                                                                 "Trust")
    lines = [("Humeur : " if french else "Mood: ") + mood_profile()] if with_title else []
    for label, key in zip(labels, ("energy", "annoyance", "curiosity", "trust")):
        value = max(0, min(100, mood[key]))
        filled = (value * 7 + 50) // 100
        lines.append("%-9s %3d %s" % (label, value, "#" * filled + " " * (7 - filled)))
    face = mood_face(mood)
    if state["gesture"]:
        lines.append(("Geste : " if french else "Gesture: ") + state["gesture"])
    else:
        lines.append(("Elle est " + FACE_FR[face]) if french else "Feeling " + face)
    return lines


def screen():
    french = int(setting("Language")["value"]) != 0
    # Wing animation (logic::RenderWings): text version of what the OLED draws.
    moving = abs(state["wingTarget"] - state["wingPos"]) > 0.01
    if moving:
        state["animUntil"] = time.time() + 0.8
    if setting("OledAnim")["value"] and time.time() < state.get("animUntil", 0):
        percent = int(max(0.0, min(1.0, state["wingPos"])) * 100)
        gap = percent * 5 // 100
        art = " " * (7 - gap) + "[]" + "=" * gap + "(O)" + "=" * gap + "[]"
        side = ("G", "D") if french else ("L", "R")
        lines = ["Ailes" if french else "Wings", "", art, "", "%s %3d%%     %s %3d%%" % (side[0], percent, side[1], percent),
                 (("en mouvement..." if french else "moving...") if moving else ("arrêtées" if french else "stopped"))]
        return {"present": state["oled"], "menu": state["debug"], "highlight": -1, "lines": lines, "animation": True}
    mode = int(setting("OledMood")["value"])
    waiting = state["state"] in ("Idle", "Manual")
    if state["debug"]:
        lines, highlight = menu.render(french)
    elif mode == 1 or (mode == 2 and waiting and time.time() % 16 >= 10):
        return {"present": state["oled"], "menu": False, "highlight": -1, "lines": mood_lines(french),
                "graphic": 6}  # logic::Graphic::Mood
    else:
        lines, highlight = ["Portal Turret", menu_info("PageState", 0, french), menu_info("PageState", 1, french),
                            menu_info("PageNetwork", 2, french), menu_info("PageNetwork", 3, french), "mock"], -1
    return {"present": state["oled"], "menu": state["debug"], "highlight": highlight, "lines": lines}


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def authorized(self):
        header = self.headers.get("Authorization", "")
        if header.startswith("Basic "):
            user, _, pw = base64.b64decode(header[6:]).decode("utf-8", "replace").partition(":")
            if (user, pw) == login:
                return True
        self.send_response(401)
        self.send_header("WWW-Authenticate", 'Basic realm="Portal Turret"')
        self.send_header("Content-Length", "0")
        self.end_headers()
        return False

    def reply(self, code, body, kind="application/json"):
        data = body.encode("utf-8") if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-cache")
        self.end_headers()
        self.wfile.write(data)

    def form(self):
        length = int(self.headers.get("Content-Length", 0))
        body = self.rfile.read(length).decode("utf-8", "replace")
        return {k: v[-1] for k, v in parse_qs(body, keep_blank_values=True).items()}

    def queue(self, line):
        # The firmware executes queued lines in loop() and logs the answer.
        words = line.split()
        echo = " ".join(words[:2]) if words and words[0].lower() == "set" else line
        log(f"web> {echo}")
        with lock:
            answer = execute(line)
        log(answer)

    def do_GET(self):
        # Captive portal checks: redirected without credentials, like the firmware.
        if self.path in ("/generate_204", "/gen_204", "/hotspot-detect.html",
                         "/library/test/success.html", "/connecttest.txt", "/ncsi.txt", "/fwlink"):
            self.send_response(302)
            self.send_header("Location", "/")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if not self.authorized():
            return
        if self.path == "/api/selftest":
            self.reply(200, (state["selftest"] or "No self-test run yet.") + "\n", "text/plain; charset=utf-8")
        elif self.path == "/api/screen":
            with lock:
                self.reply(200, json.dumps(screen()))
        elif self.path == "/api/crashlog":
            text = ("I (8123) Wing Movement Timeout\nWiFi: lost \"Livebox-3F2A\", retrying\n"
                    "Servo rotate X attached (1450 us)\n") if state["crash"] else ""
            self.reply(200, text, "text/plain; charset=utf-8")
        elif self.path == "/api/coredump":
            if state["crash"]:
                self.reply(200, b"\x7fELF" + bytes(24572), "application/octet-stream")
            else:
                self.reply(404, "no core dump", "text/plain")
        elif self.path == "/api/voices":
            with lock:
                self.reply(200, json.dumps(voices()))
        elif self.path.startswith("/api/voices/file?"):
            path = parse_qs(self.path.partition("?")[2]).get("path", [""])[0]
            folder, _, name = path.rpartition("/")
            if (folder not in VOICE_FOLDERS.values() or not name.lower().endswith(".mp3")
                    or ".." in name or "\\" in name):
                self.reply(404, "no such voice file", "text/plain")
                return
            with lock:
                audio = state["voices"].get(folder, {}).get(name)
            if audio is None:
                try:
                    with open(os.path.join(ROOT, "data", folder.strip("/"), name), "rb") as source:
                        audio = source.read()
                except (OSError, ValueError):
                    self.reply(404, "no such voice file", "text/plain")
                    return
            self.reply(200, audio, "audio/mpeg")
        elif self.path == "/api/faults":
            with lock:
                rows = state["faults"]
            if not rows:
                self.reply(404, "no fault recorded", "text/plain")
            else:
                self.reply(200, "time,uptime_s,fault,name\n" + "".join(
                    f"{f['time']},{f['uptime']},{f['fault']},{f['name']}\n" for f in rows), "text/csv")
        elif self.path == "/api/scripts":
            self.reply(200, json.dumps(scripts()))
        elif self.path.startswith("/api/scripts/file?"):
            name = self.path.split("name=", 1)[1].split("&")[0]
            text = script_text(name)
            if text is None:
                self.reply(404, "no such scenario", "text/plain")
            else:
                self.reply(200, text, "text/plain")
        elif self.path == "/api/profiles":
            self.reply(200, json.dumps(sorted(state["profiles"])))
        elif self.path == "/api/history":
            with lock:
                rows = state["history"]
            if not rows:
                self.reply(404, "no cycle yet", "text/plain")
            else:
                text = "time,uptime_s,x_mm,y_mm,distance_mm,angle_deg\n" + "".join(
                    f"{time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(h['at']))},{int(h['at'] - start)},{h['x']},{h['y']},{h['mm']},{h['deg']}\n"
                    for h in rows)
                self.reply(200, text, "text/csv")
        elif self.path == "/api/wifi/scan":
            with lock:
                scanning = time.time() < state["scanUntil"]
                self.reply(200, json.dumps({"scanning": scanning, "networks": [] if scanning else FAKE_NETWORKS}))
        elif self.path == "/":
            self.reply(200, open(PAGE, "rb").read(), "text/html; charset=utf-8")
        elif self.path == "/api/status":
            with lock:
                self.reply(200, json.dumps(status()))
        elif self.path == "/api/meta":
            self.reply(200, json.dumps(meta()))
        elif self.path == "/api/settings":
            with lock:
                rows = [dict(s, value="" if s.get("secret") else s["value"],
                             default="" if s.get("secret") else s["default"]) for s in settings]
            self.reply(200, json.dumps(rows))
        elif self.path == "/api/log":
            with lock:
                self.reply(200, "\n".join(log_lines) + "\n", "text/plain; charset=utf-8")
        else:
            self.reply(404, "not found", "text/plain")

    def origin_allowed(self):
        """Like TurretWebServer::OriginAllowed: no Origin (curl), or the page's own origin."""
        origin = self.headers.get("Origin")
        if origin is None or origin.lower() == ("http://" + self.headers.get("Host", "")).lower():
            return True
        self.reply(403, "cross-site request refused", "text/plain")
        return False

    def do_POST(self):
        if self.path == "/update":
            length = int(self.headers.get("Content-Length", 0))
            self.rfile.read(length)
            if not self.authorized() or not self.origin_allowed():
                return
            log(f"OTA start ({length} bytes)\nOTA done (simulated), rebooting")
            self.reply(200, "Update OK, rebooting (simulated)", "text/plain")
            return
        if self.path.startswith("/api/voices/upload"):
            length = int(self.headers.get("Content-Length", 0))
            body = self.rfile.read(length)
            if not self.authorized() or not self.origin_allowed():
                return
            folder = "/" + self.path.split("folder=", 1)[1].split("&")[0] if "folder=" in self.path else ""
            try:
                name, audio = voice_part(self.headers.get("Content-Type"), body)
                if folder not in VOICE_FOLDERS.values() or len(f"{folder}/{name}".encode()) > 64:
                    raise ValueError("invalid folder or path length")
            except ValueError as error:
                self.reply(400, str(error), "text/plain")
                return
            with lock:
                state["voices"].setdefault(folder, {})[name] = audio
            log(f"voice upload: {folder}/{name} ({len(audio)} bytes, simulated)")
            self.reply(200, "uploaded", "text/plain")
            return
        if self.path.startswith("/api/scripts/upload"):
            length = int(self.headers.get("Content-Length", 0))
            body = self.rfile.read(length)
            if not self.authorized() or not self.origin_allowed():
                return
            name = self.path.split("name=", 1)[1].split("&")[0] if "name=" in self.path else ""
            if not re.fullmatch(r"[A-Za-z0-9_-]{1,24}", name):
                self.reply(400, "bad scenario name (letters, digits, - and _, 24 at most)", "text/plain")
                return
            parts = body.split(b"\r\n\r\n", 1)
            text = parts[1].rsplit(b"\r\n--", 1)[0].decode("utf-8", "replace") if len(parts) > 1 else ""
            with lock:
                state["scripts"][name] = text
            self.reply(200, "uploaded", "text/plain")
            return
        if not self.authorized() or not self.origin_allowed():
            return
        data = self.form()
        if self.path == "/api/scripts/delete":
            name = data.get("name", "")
            with lock:
                known = name in state["scripts"]
                state["scripts"].pop(name, None)
            self.reply(200 if known else 404, "deleted" if known else "no such scenario (the simulator only deletes uploaded ones)", "text/plain")
        elif self.path == "/api/voices/delete":
            path = data.get("path", "")
            folder, _, name = path.rpartition("/")
            with lock:
                known = state["voices"].get(folder, {})
                if name in known:
                    del known[name]
                    self.reply(200, "deleted", "text/plain")
                else:
                    self.reply(404, "no such voice file (the simulator only deletes uploaded ones)", "text/plain")
        elif self.path == "/api/settings":
            for key, value in data.items():
                self.queue(f"set {key} {value}")
            self.reply(202, json.dumps({"queued": len(data), "refused": 0}))
        elif self.path == "/api/settings/reset":
            self.queue(("reset-settings " + data.get("group", "")).strip())
            self.reply(202, '{"queued":1}')
        elif self.path == "/api/action":
            if "cmd" not in data:
                self.reply(400, '{"error":"cmd missing"}')
                return
            self.queue(data["cmd"])
            self.reply(202, '{"queued":1}')
        elif self.path == "/api/coredump/erase":
            self.queue("coredump erase")
            self.reply(202, '{"queued":1}')
        elif self.path == "/api/reboot":
            self.queue("reboot")
            self.reply(202, '{"queued":1}')
        else:
            self.reply(404, "not found", "text/plain")


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
    log(f"This is a triumph (mock). {len(settings)} settings read from Settings.cpp")
    threading.Thread(target=simulate, daemon=True).start()
    print(f"Mock turret on http://localhost:{port}")
    ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()
