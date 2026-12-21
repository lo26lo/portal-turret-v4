"""Record deterministic, offscreen Qt frames with the original synthesized notes."""

import argparse
import os
import random
import subprocess
import tempfile
import wave
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtGui import QImage
from PySide6.QtWidgets import QApplication

from .atelier import PersonalityPanel
from .sounds import RATE, Speaker

SCENES = (4, 2, 10, 30)
FPS = 30
WIDTH, HEIGHT = 1060, 724


class Track(Speaker):
    def __init__(self):
        self.samples = bytearray()
        self.notes = {}
        self.current = b""

    def open(self):
        return True

    def close(self):
        self.stop()

    def append(self):
        n = 2 * RATE // FPS
        self.samples.extend(self.current[:n].ljust(n, b"\x00"))
        self.current = self.current[n:]


def capture(app, panel, track, dest):
    track.notes = Speaker(panel.book).notes
    panel.resize(WIDTH, HEIGHT)
    panel.actor.rng = random.Random(504)
    panel.show()
    panel.checks[1].setChecked(True)
    panel.timer.stop()
    app.processEvents()
    options = [
        "ffmpeg",
        "-loglevel",
        "error",
        "-f",
        "rawvideo",
        "-pix_fmt",
        "rgba",
        "-s",
        f"{WIDTH}x{HEIGHT}",
        "-r",
        str(FPS),
        "-i",
        "pipe:0",
        "-an",
        "-c:v",
        "libx264",
        "-threads",
        "3",
        "-pix_fmt",
        "yuv420p",
        "-crf",
        "18",
    ]
    with tempfile.TemporaryDirectory() as folder:
        video, audio = Path(folder) / "demo.mp4", Path(folder) / "notes.wav"
        with subprocess.Popen([*options, str(video)], stdin=subprocess.PIPE) as proc:
            for index in SCENES:
                panel.perform(index)
                panel.timer.stop()
                scene = panel.actor.scene
                total = sum(beat[2] for beat in scene["beats"]) + 600
                for k in range(total * FPS // 1000):
                    app.processEvents()
                    frame = panel.grab()
                    if index == 4 and k == 55:
                        if not frame.save(str(dest / "compagnon.png")):
                            raise OSError("Could not save image")
                    image = frame.toImage().convertToFormat(QImage.Format_RGBA8888)
                    if image.width() != WIDTH or image.height() != HEIGHT:
                        raise ValueError("Render at 100% scaling.")
                    proc.stdin.write(image.constBits())
                    track.append()
                    ms = ((k + 1) * 1000 // FPS) - (k * 1000 // FPS)
                    panel.actor.advance(ms)
                    panel.stage.advance(ms)
                    if cue := panel.actor.take_sound():
                        track.play(cue)
                    panel._present()
            proc.stdin.close()
            if proc.wait():
                raise RuntimeError("ffmpeg failed")
        with wave.open(str(audio), "wb") as sound:
            sound.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
            sound.writeframes(track.samples)
        subprocess.run(
            [
                "ffmpeg",
                "-loglevel",
                "error",
                "-n",
                "-i",
                str(video),
                "-i",
                str(audio),
                "-c:v",
                "copy",
                "-c:a",
                "aac",
                "-movflags",
                "+faststart",
                str(dest / "compagnon.mp4"),
            ],
            check=True,
        )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    dest = parser.parse_args().directory
    dest.mkdir(parents=True, exist_ok=False)
    app = QApplication([])
    app.setStyle("Fusion")
    track = Track()
    panel = PersonalityPanel(speaker=track)
    try:
        capture(app, panel, track, dest)
    finally:
        panel.close()


if __name__ == "__main__":
    main()
