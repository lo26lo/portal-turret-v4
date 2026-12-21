"""Pack the portable director + LED renderer into one standalone micro:bit V2 main.py."""

import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent


def compact(book):
    # No translations, thoughts, or RGB strings in the microcontroller heap.
    return {
        "profiles": [[None, *p[1:]] for p in book["profiles"]],
        "emotions": {k: [None, None, *e[2:]] for k, e in book["emotions"].items()},
        "sounds": book["sounds"],
        "scenes": [{k: s[k] for k in ("secret", "sleep", "beats")} for s in book["scenes"]],
    }


def firmware():
    book = json.loads((ROOT / "personality.json").read_text(encoding="utf-8"))
    engine = (ROOT / "director.py").read_text(encoding="utf-8")
    display = (ROOT / "microbit_display.py").read_text(encoding="utf-8")
    # The entry point uses only the micro:bit V2 built-in display and speaker.
    return engine + "\n\n" + display + "\n\nshow_companion(" + repr(compact(book)) + ")\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="empty output folder, e.g. /tmp/compagnon")
    parser.add_argument("--hex", action="store_true", help="also build a local .hex using uflash 2.0.0")
    args = parser.parse_args()
    source = firmware()
    if args.hex:
        import uflash

        image = uflash.embed_fs_uhex(uflash._RUNTIME, source.encode("ascii"))
    args.directory.mkdir(exist_ok=True, parents=True)
    dest = args.directory / "main.py"
    with dest.open("x", encoding="ascii") as stream:
        stream.write(source)
    print(dest)
    if args.hex:
        image_path = args.directory / "Compagnon-v2.hex"
        with image_path.open("x", encoding="ascii", newline="\n") as stream:
            stream.write(image)
        print(image_path)


if __name__ == "__main__":
    main()
