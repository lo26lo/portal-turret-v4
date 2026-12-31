"""Make a film for the eye's film player (branch claude/oeil-moteur-film).

A film is the disc of the eye (432 x 432, screen pixels 17 to 448) as baseline
JPEG images, one per frame, in a small container read by ecran.cpp:
  "OFLM", width, height, images, frames per second (uint16, little endian),
  images + 1 offsets (uint32, from the start of the JPEG data), the JPEG data.

  python outil/film.py clip.mp4 sortie.film [--ips 30] [--qualite 90] [--444]
                       [--debut 0] [--duree 0]

The source is a 466 x 466 video (or larger, scaled down with Lanczos), ideally
rendered from the vector drawings: the eye decodes these frames at full size,
without the 192 -> 432 enlargement of the historical clips.
"""

import argparse
import io
import struct
import sys

import imageio_ffmpeg
from PIL import Image

SCREEN, FILM, ORIGIN = 466, 432, 17


def frames(path, ips, debut, duree):
    """The frames of the video at `ips` per second, as 466 x 466 RGB images."""
    reader = imageio_ffmpeg.read_frames(path, pix_fmt="rgb24")
    meta = next(reader)
    width, height = meta["size"]
    source_fps = meta.get("fps") or 60
    step, t, k = source_fps / ips, 0.0, 0
    for raw in reader:
        if k >= round(t):
            seconds = k / source_fps
            if seconds >= debut and (not duree or seconds < debut + duree):
                image = Image.frombytes("RGB", (width, height), raw)
                if (width, height) != (SCREEN, SCREEN):
                    image = image.resize((SCREEN, SCREEN), Image.LANCZOS)
                yield image
            t += step
        k += 1


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("source")
    parser.add_argument("sortie")
    parser.add_argument("--ips", type=int, default=30)
    parser.add_argument("--qualite", type=int, default=90)
    parser.add_argument("--444", dest="full_chroma", action="store_true", help="no chroma subsampling (sharper red edges)")
    parser.add_argument("--debut", type=float, default=0)
    parser.add_argument("--duree", type=float, default=0)
    args = parser.parse_args()
    blobs = []
    for image in frames(args.source, args.ips, args.debut, args.duree):
        disc = image.crop((ORIGIN, ORIGIN, ORIGIN + FILM, ORIGIN + FILM))
        out = io.BytesIO()
        disc.save(out, "JPEG", quality=args.qualite, subsampling=0 if args.full_chroma else 2, optimize=True,
                  progressive=False)
        blobs.append(out.getvalue())
    if not blobs:
        sys.exit("no frame read")
    offsets, total = [], 0
    for blob in blobs:
        offsets.append(total)
        total += len(blob)
    offsets.append(total)
    with open(args.sortie, "wb") as f:
        f.write(b"OFLM" + struct.pack("<4H", FILM, FILM, len(blobs), args.ips))
        f.write(struct.pack("<%dI" % len(offsets), *offsets))
        for blob in blobs:
            f.write(blob)
    size = 12 + 4 * len(offsets) + total
    print(f"{args.sortie}: {len(blobs)} images, {size} octets, {total // len(blobs)} octets par image en moyenne, "
          f"plus grande {max(len(b) for b in blobs)}")


if __name__ == "__main__":
    main()
