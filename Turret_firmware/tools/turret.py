#!/usr/bin/env python3
"""Command line client of the Portal Turret web API (Python 3, standard library only).

    python tools/turret.py [--host 192.168.4.1] [--user Admin] [--password 1234] <command> [args]

Commands:
    status [field]           the status JSON, or one field ("radar.alive", "stats.cycles")
    meta                     the lists of the page (faults, voices, servos, texts)
    cmd "<console line>"     runs a console command, prints its answer (from the log)
    get [Key]                one setting or all of them (key = value)
    set Key value            changes a setting (same answer as the console)
    settings                 the setting table as JSON
    export file.json         saves every setting but the passwords
    import file.json         restores the settings of such a file
    log [--follow]           the log tail, or keeps printing new lines
    screen [key ...]         the debug screen; keys: a al b bl cw ccw push hold
    history [file.csv]       the cycle history (prints it, or saves it)
    coredump file.elf        downloads the core dump
    crashlog                 the log of the previous run
    scripts                  the scenarios on the turret
    upload firmware.bin      firmware update (the turret reboots)
    reboot

The host can be "portal-turret.local" on the home network, or "127.0.0.1:8080"
for the simulator (tools/mock_server.py). Environment variables TURRET_HOST,
TURRET_USER and TURRET_PASSWORD give the defaults.
"""
import argparse
import base64
import json
import os
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request

SECRETS = frozenset({"appassword", "stapassword", "webpassword"})
MAX_BACKUP_BYTES = 1024 * 1024


def confidential(row):
    return bool(row.get("secret")) or row["key"].strip().casefold() in SECRETS


def public_settings(rows):
    """Validate a snapshot before opening any local backup for writing."""
    if not isinstance(rows, list) or not rows:
        raise ValueError("no settings received")
    values = {}
    seen = set()
    for row in rows:
        key = row.get("key") if isinstance(row, dict) else None
        if not isinstance(key, str) or not key.strip() or key.strip().casefold() in seen or "value" not in row:
            raise ValueError("invalid or duplicate setting")
        seen.add(key.strip().casefold())
        if not confidential(row):
            if type(row["value"]) not in (str, int, bool):
                raise ValueError(f"invalid value for {key}")
            values[key] = row["value"]
    if not values:
        raise ValueError("no public settings received")
    return values


def save_file(path, content):
    """Publish only complete, nonempty downloads, using the destination filesystem."""
    if not content:
        raise ValueError("empty response, previous file left intact")
    tmp = tempfile.NamedTemporaryFile(mode="wb", dir=os.path.dirname(os.path.abspath(path)), delete=False)
    try:
        with tmp:
            if tmp.write(content) != len(content):
                raise OSError("incomplete file write")
            tmp.flush()
            os.fsync(tmp.fileno())
        os.replace(tmp.name, path)
    except BaseException:
        try:
            os.unlink(tmp.name)
        except FileNotFoundError:
            pass
        raise


def write_backup(path, rows):
    values = public_settings(rows)
    payload = json.dumps(values, indent=2, ensure_ascii=False).encode("utf-8")
    if len(payload) > MAX_BACKUP_BYTES:
        raise ValueError("backup exceeds 1 MiB")
    save_file(path, payload)
    return len(values)


def _unique_keys(pairs):
    seen = set()
    for key, _ in pairs:
        normalized = key.strip().casefold()
        if not normalized or normalized in seen:
            raise ValueError("empty or duplicate key in backup")
        seen.add(normalized)
    return dict(pairs)


def read_backup(path):
    with open(path, "rb") as file:
        payload = file.read(MAX_BACKUP_BYTES + 1)
    if len(payload) > MAX_BACKUP_BYTES:
        raise ValueError("backup exceeds 1 MiB")
    try:
        values = json.loads(payload.decode("utf-8-sig"), object_pairs_hook=_unique_keys)
    except RecursionError:
        raise ValueError("backup is nested too deeply") from None
    if not isinstance(values, dict) or not values:
        raise ValueError("expected a non-empty JSON object of settings")
    if any(type(value) not in (str, int, bool) for value in values.values()):
        raise ValueError("expected string, integer or boolean settings")
    return values


def setting_text(value):
    return str(value).lower() if isinstance(value, bool) else str(value)


def import_values(values, rows):
    known = public_settings(rows)
    data = {}
    for key, value in values.items():
        if key not in known:
            continue
        if type(value) is not type(known[key]) or (isinstance(value, str) and any(c in value for c in "\r\n\0")):
            raise ValueError(f"invalid value for {key}")
        data[key] = setting_text(value)
    if not data:
        raise ValueError("no known public settings to import")
    return data


def log_delta(before, after):
    """A rolling log may drop one or more complete lines on each read."""
    if after.startswith(before):
        return after[len(before):]
    old = before.splitlines(keepends=True)
    new = after.splitlines(keepends=True)
    for n in range(min(len(old), len(new)), 0, -1):
        if old[-n:] == new[:n]:
            return "".join(new[n:])
    return "\n[log continuity lost]\n" + after


class Turret:
    def __init__(self, host, user, password):
        self.base = "http://" + host
        self.auth = "Basic " + base64.b64encode(f"{user}:{password}".encode()).decode()

    def request(self, path, data=None, raw=False, content_type=None, method=None):
        body = None
        if data is not None:
            body = data if isinstance(data, bytes) else urllib.parse.urlencode(data).encode()
        request = urllib.request.Request(self.base + path, data=body, method=method)
        request.add_header("Authorization", self.auth)
        if data is not None:
            request.add_header("Origin", self.base)
        if content_type:
            request.add_header("Content-Type", content_type)
        try:
            with urllib.request.urlopen(request, timeout=20) as response:
                content = response.read()
        except urllib.error.HTTPError as error:
            if error.code == 401:
                sys.exit("401: wrong user or password (--user, --password)")
            if error.code == 404:
                return None
            sys.exit(f"HTTP {error.code}: {error.read().decode('utf-8', 'replace')}")
        except urllib.error.URLError as error:
            sys.exit(f"cannot reach {self.base}: {error.reason}")
        return content if raw else content.decode("utf-8", "replace")

    def json(self, path):
        try:
            return json.loads(self.request(path))
        except (TypeError, ValueError):
            sys.exit(f"invalid or missing JSON response from {path}")

    def command(self, line, wait=0.5):
        """Queues a console command and returns the log lines that followed it."""
        before = self.request("/api/log")
        self.request("/api/action", {"cmd": line})
        time.sleep(wait)
        after = self.request("/api/log")
        new = after[len(before):] if after.startswith(before) else after
        lines = new.splitlines()
        # The firmware echoes "web> <line>" first, then the answer.
        words = line.split()
        echo = " ".join(words[:2]) if words and words[0].lower() == "set" else line
        for i, text in enumerate(lines):
            if text.endswith(("web> " + echo, "web> " + line)):
                return "\n".join(lines[i + 1:])
        return "\n".join(lines)


def field(data, path):
    for part in path.split("."):
        data = data[part]
    return data


def main():
    # The turret answers in UTF-8 (French screen texts): never let a Windows console code page break it.
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--host", default=os.environ.get("TURRET_HOST", "192.168.4.1"))
    parser.add_argument("--user", default=os.environ.get("TURRET_USER", "Admin"))
    parser.add_argument("--password", default=os.environ.get("TURRET_PASSWORD", "1234"))
    parser.add_argument("command", nargs="?", default="status")
    parser.add_argument("args", nargs="*")
    parser.add_argument("--follow", action="store_true", help="log: keep printing new lines")
    options = parser.parse_args()
    turret = Turret(options.host, options.user, options.password)
    command, args = options.command, options.args

    if command == "status":
        status = turret.json("/api/status")
        print(json.dumps(field(status, args[0]) if args else status, indent=2))
    elif command == "meta":
        print(json.dumps(turret.json("/api/meta"), indent=2, ensure_ascii=False))
    elif command == "cmd":
        print(turret.command(" ".join(args)))
    elif command == "get":
        print(turret.command("get " + " ".join(args)))
    elif command == "set":
        if len(args) < 2:
            sys.exit("usage: set Key value")
        print(turret.command(f"set {args[0]} {' '.join(args[1:])}"))
    elif command == "settings":
        print(json.dumps(turret.json("/api/settings"), indent=2))
    elif command == "export":
        path = args[0] if args else "turret-settings.json"
        try:
            count = write_backup(path, turret.json("/api/settings"))
        except (ValueError, OSError) as error:
            sys.exit(f"export failed: {error}")
        print(f"{count} settings saved to {path} (passwords excluded)")
    elif command == "import":
        if not args:
            sys.exit("usage: import file.json")
        try:
            values = read_backup(args[0])
            data = import_values(values, turret.json("/api/settings"))
        except (ValueError, OSError) as error:
            sys.exit(f"import failed: {error}")
        turret.request("/api/settings", data)
        print(f"{len(data)} settings sent, unconfirmed; ignored keys: {sorted(set(values) - data.keys()) or 'none'}")
    elif command == "log":
        text = turret.request("/api/log")
        print(text, end="" if text.endswith("\n") else "\n")
        while options.follow:
            time.sleep(1)
            new = turret.request("/api/log")
            print(log_delta(text, new), end="", flush=True)
            text = new
    elif command == "screen":
        for key in args:
            turret.request("/api/action", {"cmd": "key " + key})
            time.sleep(0.2)
        screen = turret.json("/api/screen")
        for i, line in enumerate(screen.get("lines", [])):
            marker = ">" if i == screen.get("highlight") else " "
            print(f"{marker} {line}")
        print("(" + ("OLED present" if screen.get("present") else "no OLED") + ", "
              + ("menu" if screen.get("menu") else "status page") + ")")
    elif command == "history":
        csv = turret.request("/api/history")
        if not csv:
            print("no cycle yet")
        elif args:
            try:
                save_file(args[0], csv.encode("utf-8"))
            except (OSError, ValueError) as error:
                sys.exit(f"save failed: {error}")
            print(f"{csv.count(chr(10)) - 1} cycles saved to {args[0]}")
        else:
            print(csv, end="")
    elif command == "coredump":
        data = turret.request("/api/coredump", raw=True)
        if not data:
            print("no core dump")
        else:
            path = args[0] if args else "coredump.elf"
            try:
                save_file(path, data)
            except (OSError, ValueError) as error:
                sys.exit(f"save failed: {error}")
            print(f"{len(data)} bytes saved to {path}")
    elif command == "crashlog":
        print(turret.request("/api/crashlog") or "(none)")
    elif command == "scripts":
        print(", ".join(turret.json("/api/scripts")) or "none")
    elif command == "upload":
        if not args:
            sys.exit("usage: upload firmware.bin")
        with open(args[0], "rb") as file:
            firmware = file.read()
        boundary = "----TurretFirmware"
        body = (f"--{boundary}\r\nContent-Disposition: form-data; name=\"firmware\"; filename=\"firmware.bin\"\r\n"
                f"Content-Type: application/octet-stream\r\n\r\n").encode() + firmware + f"\r\n--{boundary}--\r\n".encode()
        print(f"uploading {len(firmware)} bytes...")
        print(turret.request("/update", body, content_type=f"multipart/form-data; boundary={boundary}"))
    elif command == "reboot":
        turret.request("/api/reboot", {})
        print("rebooting")
    else:
        sys.exit(f"unknown command {command!r} (see --help)")


if __name__ == "__main__":
    main()
