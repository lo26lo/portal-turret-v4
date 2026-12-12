#!/usr/bin/env python3
"""Checks that the README documents every setting of the firmware.

The settings are the rows of the Settings constructor (src/settings/Settings.cpp):
{"Key", "Label", "Group", SettingType::X, default[, min, max[, "options"]]}.
Section 8 of README.md must have a row for each key (a row may list several
keys, "`HallOpenL` / `HallOpenR`"), its group and its default must agree with
the table, and it must not list a key that no longer exists.
Run from Turret_firmware/ (the CI does); exit code 1 on a mismatch.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def firmware_settings():
    text = open(os.path.join(ROOT, "src", "settings", "Settings.cpp"), encoding="utf-8").read()
    pattern = re.compile(r'\{"(\w+)",\s*"[^"]*",\s*"([^"]+)",\s*SettingType::(\w+),\s*([^{}]*?)\}')
    rows = {}
    for key, group, kind, rest in pattern.findall(text):
        first = rest.split(",")[0].strip()
        if kind == "Str":
            default = first.strip('"')
        elif kind == "Bool":
            default = first
        else:
            default = re.sub(r"\(\w+\)", "", first)
        rows[key] = (group, default)
    return rows


def readme_settings():
    text = open(os.path.join(ROOT, "README.md"), encoding="utf-8").read()
    start = text.index("## 8. Settings")
    end = text.index("## 9.", start)
    rows = {}
    for line in text[start:end].splitlines():
        if not line.startswith("| `"):
            continue
        cells = [c.strip() for c in re.split(r"(?<!\\)\|", line)[1:-1]]
        keys = re.findall(r"`(\w+)`", cells[0])
        group = cells[1] if len(cells) > 1 else ""
        default = cells[2].strip("`") if len(cells) > 2 else ""
        for key in keys:
            # A second row for a key ("`LedEffect` = 2") documents one value: no default to compare.
            if key in rows:
                continue
            rows[key] = (group, default)
    return rows


def main():
    firmware = firmware_settings()
    readme = readme_settings()
    bad = 0
    for key in sorted(set(firmware) - set(readme)):
        print("README section 8 does not list the setting:", key)
        bad += 1
    for key in sorted(set(readme) - set(firmware)):
        print("README section 8 lists a setting the firmware does not have:", key)
        bad += 1
    for key in sorted(set(firmware) & set(readme)):
        group, default = firmware[key]
        rgroup, rdefault = readme[key]
        if rgroup != group:
            print("group of %s: README says %r, firmware %r" % (key, rgroup, group))
            bad += 1
        # Defaults written with a unit, a slash (two keys) or "(empty)" are not compared.
        simple = re.fullmatch(r"-?\w+", rdefault) is not None
        if simple and rdefault != default:
            print("default of %s: README says %r, firmware %r" % (key, rdefault, default))
            bad += 1
    print("check_settings: %d settings in the firmware, %d in the README" % (len(firmware), len(readme)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
