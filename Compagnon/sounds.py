"""Short, original pitched glides. No voice files, network, or sample packs."""

import math
import sys
from array import array

RATE = 24000


def synthesize(start, end, length):
    samples = array("h")
    count = RATE * length // 1000
    for n in range(count):
        t = n / RATE
        phase = 2 * math.pi * t * (start + (end - start) * n / (2 * count))
        volume = min(1, n / 240, (count - n - 1) / 600) * math.exp(-1.45 * n / count)
        wave = math.sin(phase) + 0.16 * math.sin(phase * 2) + 0.08 * math.sin(phase * 3)
        samples.append(round(6200 * volume * wave))
    if sys.byteorder != "little":
        samples.byteswap()
    return samples.tobytes()


class Speaker:
    def __init__(self, book):
        self.notes = {name: synthesize(*values) for name, values in book["sounds"].items()}
        self.device = None
        self.current = b""

    def _stream(self):
        frames = yield b""
        while True:
            size = frames * 2
            data, self.current = self.current[:size], self.current[size:]
            frames = yield data.ljust(size, b"\x00")

    def open(self, backends=None):
        if self.device is not None:
            return True
        try:
            import miniaudio
        except ImportError:
            return False
        try:
            self.device = miniaudio.PlaybackDevice(
                nchannels=1, sample_rate=RATE, buffersize_msec=60, backends=backends
            )
            generator = self._stream()
            next(generator)
            self.device.start(generator)
        except (OSError, miniaudio.MiniaudioError):
            self.close()
            return False
        return True

    def play(self, name):
        self.current = self.notes[name]

    def stop(self):
        self.current = b""

    def close(self):
        if self.device is not None:
            self.device.close()
            self.device = None
        self.current = b""
