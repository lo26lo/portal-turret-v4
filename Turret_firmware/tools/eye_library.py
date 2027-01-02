#!/usr/bin/env python3
"""Packs the 37 clips and the 15 scenes of the AMOLED eye for the desktop client (its Eye
studio tab): reads what the eye's firmware is compiled from and writes
tools/turret_app/assets/eye_clips.xz. To run again when the clips change:

    python tools/eye_library.py            (from Turret_firmware/)
    python tools/eye_library.py --check    says whether the file is up to date

Content, before compression: "OCLI", three sizes, the names (one per line, those of the
scenes after their length in milliseconds), the bank of the clips as the engine reads it
(Eye_firmware/outil/vecto.cjs), and the seventeen settings of the scenes (Eye_firmware/
Sources/partition.cjs), all the values of a setting together.
"""

import lzma
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
EYE = os.path.join(HERE, "..", "..", "Eye_firmware")
TARGET = os.path.join(HERE, "turret_app", "assets", "eye_clips.xz")
CLIPS = 37


def read(*path):
    with open(os.path.join(EYE, *path), encoding="utf-8") as source:
        return source.read()


def bank():
    """The bank of the clips: numbers of sixteen bytes in an assembler source."""
    words = re.findall(r"0x([0-9a-f]{32})", read("OeilTourelle", "src", "vecto_banque.h"))
    return b"".join(bytes.fromhex(word)[::-1] for word in words)


def clip_names():
    """Their full names, in the order of the firmware."""
    keys = re.findall(r'\{(\d+),"(\w+)"\}', read("OeilTourelle", "src", "catalogue.h"))[1:]
    titles = dict(re.findall(r"\['(\w+)','([A-ZÀ-Ý][^']*)'", read("Sources", "vectoriel.js")))
    return [titles[key] for _, key in keys]


def scenes():
    """[(milliseconds, name)] and the settings, picture by picture."""
    text = read("OeilTourelle", "src", "partitionJeu.h")
    names = re.findall(r'"([^"]+)"', text[text.index("noms[]"):text.index("durees[]")])
    lengths = re.findall(r"\d+", text[text.index("durees[]=") + 9:text.index("constexpr int debut")])
    rows = re.findall(r"^\{([-0-9,]+)\}", text[text.index("cles[]"):], re.M)
    return list(zip(lengths, names)), [tuple(map(int, row.split(","))) for row in rows]


def content():
    plans, rows = scenes()
    names = "\n".join(clip_names() + [f"{length} {name}" for length, name in plans]).encode("utf-8")
    columns = b"".join(struct.pack(f"<{len(rows)}h", *column) for column in zip(*rows))
    clips = bank()
    return struct.pack("<4s3I", b"OCLI", len(names), len(clips), len(columns)) + names + clips + columns


def up_to_date(path=TARGET):
    with lzma.open(path) as source:
        return source.read() == content()


def main():
    if "--check" in sys.argv[1:]:
        ok = up_to_date()
        print("up to date" if ok else "the clips changed: run python tools/eye_library.py")
        return 0 if ok else 1
    filters = [{"id": lzma.FILTER_LZMA2, "preset": 9 | lzma.PRESET_EXTREME, "lc": 2, "lp": 1, "pb": 1}]
    data = lzma.compress(content(), check=lzma.CHECK_CRC32, filters=filters)
    with open(TARGET, "wb") as target:
        target.write(data)
    print(f"{os.path.relpath(TARGET)}: {len(data)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
