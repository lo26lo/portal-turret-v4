"""HTTP side of the desktop client: the turret's API (web/TurretWebServer.cpp),
called from a worker thread so that the window never waits on the network."""
import base64
import json
import time
import urllib.error
import urllib.parse
import urllib.request


class ApiError(Exception):
    pass


class TurretApi:
    def __init__(self, host="192.168.4.1", user="Admin", password="1234"):
        self.set_login(host, user, password)

    def set_login(self, host, user, password):
        self.host = host.strip().rstrip("/")
        if self.host.startswith("http://"):
            self.host = self.host[7:]
        self.base = "http://" + self.host
        self.auth = "Basic " + base64.b64encode(f"{user}:{password}".encode()).decode()

    def request(self, path, data=None, raw=False, content_type=None, timeout=10):
        body = None
        if data is not None:
            body = data if isinstance(data, bytes) else urllib.parse.urlencode(data).encode()
        request = urllib.request.Request(self.base + path, data=body)
        request.add_header("Authorization", self.auth)
        # Same origin as a browser page would send: the firmware refuses foreign origins.
        request.add_header("Origin", self.base)
        if content_type:
            request.add_header("Content-Type", content_type)
        try:
            with urllib.request.urlopen(request, timeout=timeout) as response:
                content = response.read()
        except urllib.error.HTTPError as error:
            if error.code == 401:
                raise ApiError("wrong user or password")
            if error.code == 404:
                return None
            raise ApiError(f"HTTP {error.code}: {error.read().decode('utf-8', 'replace')[:200]}")
        except (urllib.error.URLError, OSError) as error:
            raise ApiError(f"cannot reach {self.host}: {getattr(error, 'reason', error)}")
        return content if raw else content.decode("utf-8", "replace")

    def get_json(self, path, expected=dict):
        text = self.request(path)
        if text is None:
            raise ApiError(f"missing JSON response from {path}")
        try:
            result = json.loads(text)
        except ValueError as error:
            raise ApiError(f"invalid JSON from {path}") from error
        if not isinstance(result, expected):
            raise ApiError(f"unexpected JSON type from {path}")
        return result

    def status(self):
        status = self.get_json("/api/status")
        if not isinstance(status, dict) or not isinstance(status.get("state"), str):
            raise ApiError("invalid status document")
        return status

    def meta(self):
        return self.get_json("/api/meta")

    def settings(self):
        rows = self.get_json("/api/settings", list)
        if not rows or any(not isinstance(row, dict) or not isinstance(row.get("key"), str)
                           or "value" not in row for row in rows):
            raise ApiError("invalid settings document")
        return rows

    def log(self):
        return self.request("/api/log") or ""

    def screen(self):
        return self.get_json("/api/screen")

    def scripts(self):
        return self.get_json("/api/scripts", list) or []

    def selftest(self):
        return self.request("/api/selftest") or ""

    def history(self):
        return self.request("/api/history")

    def crashlog(self):
        return self.request("/api/crashlog") or ""

    def coredump(self):
        return self.request("/api/coredump", raw=True)

    def wifi_scan(self):
        return self.get_json("/api/wifi/scan")

    def command(self, line):
        """Queues a console command; its answer appears in the log."""
        self.request("/api/action", {"cmd": line})

    def command_answer(self, line, wait=0.5):
        """Queues a console command and returns the log lines that followed it."""
        before = self.log()
        self.command(line)
        time.sleep(wait)
        after = self.log()
        new = after[len(before):] if after.startswith(before) else after
        lines = new.splitlines()
        words = line.split()
        echo = " ".join(words[:2]) if words and words[0].lower() == "set" else line
        for i, text in enumerate(lines):
            if text.endswith(("web> " + echo, "web> " + line)):
                return "\n".join(lines[i + 1:])
        return "\n".join(lines)

    def set_settings(self, values):
        """{key: text}: each becomes a "set" command on the turret."""
        self.request("/api/settings", values)

    def reset_settings(self, group=""):
        self.request("/api/settings/reset", {"group": group} if group else {})

    def reboot(self):
        self.request("/api/reboot", {})

    def erase_coredump(self):
        self.request("/api/coredump/erase", {})

    def profiles(self):
        return self.get_json("/api/profiles", list) or []

    def script_text(self, name):
        return self.request("/api/scripts/file?" + urllib.parse.urlencode({"name": name}))

    def delete_script(self, name):
        return self.request("/api/scripts/delete", {"name": name})

    def upload_script(self, name, text):
        boundary = "----TurretScript"
        body = (f"--{boundary}\r\nContent-Disposition: form-data; name=\"file\"; filename=\"{name}.txt\"\r\n"
                f"Content-Type: text/plain\r\n\r\n").encode() + text.encode("utf-8") + f"\r\n--{boundary}--\r\n".encode()
        return self.request("/api/scripts/upload?" + urllib.parse.urlencode({"name": name}), body,
                            content_type=f"multipart/form-data; boundary={boundary}", timeout=30)

    def faults(self):
        return self.request("/api/faults")

    def voices(self):
        return self.get_json("/api/voices") or {"folders": [], "used": 0, "total": 0}

    def voice_file(self, path):
        return self.request("/api/voices/file?" + urllib.parse.urlencode({"path": path}), raw=True)

    def delete_voice(self, path):
        return self.request("/api/voices/delete", {"path": path})

    def upload_voice(self, folder, name, data):
        boundary = "----TurretVoice"
        body = (f"--{boundary}\r\nContent-Disposition: form-data; name=\"file\"; filename=\"{name}\"\r\n"
                f"Content-Type: audio/mpeg\r\n\r\n").encode() + data + f"\r\n--{boundary}--\r\n".encode()
        return self.request("/api/voices/upload?" + urllib.parse.urlencode({"folder": folder.strip("/")}), body,
                            content_type=f"multipart/form-data; boundary={boundary}", timeout=120)

    def upload_firmware(self, data, progress=None):
        boundary = "----TurretFirmware"
        body = (f"--{boundary}\r\nContent-Disposition: form-data; name=\"firmware\"; filename=\"firmware.bin\"\r\n"
                f"Content-Type: application/octet-stream\r\n\r\n").encode() + data + f"\r\n--{boundary}--\r\n".encode()
        return self.request("/update", body, content_type=f"multipart/form-data; boundary={boundary}", timeout=180)

    def close(self):
        pass


# ---------------------------------------------------------------- serial (COM port)

def is_serial_port(name):
    """COM3, /dev/ttyACM0, /dev/cu.usbmodem...: a serial port rather than a host name."""
    name = name.strip()
    return name.upper().startswith("COM") and name[3:].isdigit() or name.startswith("/dev/")


def list_serial_ports():
    """[(device, description)], the turrets (Espressif VID 303A) first; [] without pyserial."""
    try:
        from serial.tools import list_ports
    except ImportError:
        return []
    ports = list(list_ports.comports())
    ports.sort(key=lambda p: (getattr(p, "vid", None) != 0x303A, p.device))
    return [(p.device, p.description or "") for p in ports]


def find_turret_port():
    """The COM port of a plugged-in turret (Espressif USB, VID 303A), or None."""
    try:
        from serial.tools import list_ports
    except ImportError:
        return None
    for port in list_ports.comports():
        if getattr(port, "vid", None) == 0x303A:
            return port.device
    return None


class SerialTurretApi(TurretApi):
    """The same API over the USB console (control/ActionsApi.cpp in the firmware):
    "api get <id> <path>" answers the body of a web route, "api cmd <id> <line>"
    runs a console command; each answer comes back as a frame
    \\x1e@API <id> <status> <length>\\n<body>\\n. Everything else the turret prints
    is its live log, kept here (log() returns it).
    Not over serial: core dump, voice files, and the uploads (firmware, voices,
    scenarios), which need the HTTP routes."""

    MARK = b"\x1e@API "
    LOG_MAX = 32 * 1024

    def __init__(self, port):
        self.port_name = port.strip()
        self.host = self.port_name
        self.link = None
        self.buffer = b""
        self.live_log = ""
        self.next_id = 0
        self.log_loaded = False

    def set_login(self, host, user, password):
        self.close()
        self.port_name = self.host = host.strip()

    def close(self):
        if self.link is not None:
            try:
                self.link.close()
            except Exception:
                pass
        self.link = None

    def _open(self):
        if self.link is not None:
            return
        try:
            import serial
        except ImportError:
            raise ApiError("the COM port needs pyserial: pip install pyserial")
        try:
            self.link = serial.Serial(self.port_name, 115200, timeout=0.1, write_timeout=2)
        except Exception as error:
            raise ApiError(f"cannot open {self.port_name}: {error}")
        self.buffer = b""

    def _keep_log(self, data):
        if data:
            self.live_log += data.decode("utf-8", "replace").replace("\r", "")
            if len(self.live_log) > self.LOG_MAX:
                cut = self.live_log.find("\n", len(self.live_log) - self.LOG_MAX)
                self.live_log = self.live_log[cut + 1:] if cut >= 0 else self.live_log[-self.LOG_MAX:]

    def _transact(self, kind, argument, timeout=8.0):
        """Sends one api line and returns (status, body bytes) of its frame."""
        line = f"api {kind} {self.next_id} {argument}"
        if len(line.encode("utf-8")) > 126:
            raise ApiError("command too long for the serial console (126 characters at most)")
        frame_id = str(self.next_id)
        self.next_id += 1
        self._open()
        try:
            self.link.write((line + "\n").encode("utf-8"))
            deadline = time.time() + timeout
            while time.time() < deadline:
                self.buffer += self.link.read(4096)
                while True:
                    start = self.buffer.find(self.MARK)
                    if start < 0:
                        keep = max(0, len(self.buffer) - len(self.MARK))  # a mark may be cut in two
                        self._keep_log(self.buffer[:keep])
                        self.buffer = self.buffer[keep:]
                        break
                    self._keep_log(self.buffer[:start])
                    self.buffer = self.buffer[start:]
                    end = self.buffer.find(b"\n")
                    if end < 0:
                        break
                    parts = self.buffer[len(self.MARK):end].split()
                    if len(parts) != 3 or not parts[2].isdigit():
                        self._keep_log(self.buffer[:end + 1])  # not a frame after all
                        self.buffer = self.buffer[end + 1:]
                        continue
                    length = int(parts[2])
                    total = end + 1 + length + 1
                    if len(self.buffer) < total:
                        break
                    body = self.buffer[end + 1:end + 1 + length]
                    self.buffer = self.buffer[total:]
                    if parts[0].decode() == frame_id:
                        return int(parts[1]), body
        except ApiError:
            raise
        except Exception as error:
            self.close()
            raise ApiError(f"{self.port_name}: {error}")
        raise ApiError(f"{self.port_name}: no answer (is the turret firmware older than the serial API?)")

    def request(self, path, data=None, raw=False, content_type=None, timeout=10):
        if raw or content_type:
            raise ApiError("not available over the COM port: use the WiFi connection")
        if data is None:
            status, body = self._transact("get", path)
            if status == 404:
                return None
            if status != 200:
                raise ApiError(f"{status}: {body.decode('utf-8', 'replace')[:200]}")
            return body.decode("utf-8", "replace")
        # The POST routes of the page, as console commands.
        if path == "/api/action":
            self._transact("cmd", data["cmd"])
        elif path == "/api/settings":
            for key, value in data.items():
                self._transact("cmd", f"set {key} {value}")
        elif path == "/api/settings/reset":
            self._transact("cmd", ("reset-settings " + data.get("group", "")).strip())
        elif path == "/api/reboot":
            self._transact("cmd", "reboot")
        elif path == "/api/coredump/erase":
            self._transact("cmd", "coredump erase")
        else:
            raise ApiError("not available over the COM port: use the WiFi connection")
        return ""

    def command_answer(self, line, wait=0.0):
        status, body = self._transact("cmd", line, timeout=15.0)
        return body.decode("utf-8", "replace")

    def log(self):
        # The live log arrives between the frames (the status poll every second
        # drains it); the first time, the turret's own tail comes before it.
        if not self.log_loaded:
            self.log_loaded = True
            tail = self.request("/api/log") or ""
            self.live_log = tail + self.live_log
        return self.live_log
