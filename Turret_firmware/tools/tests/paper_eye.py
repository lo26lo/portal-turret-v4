"""An AMOLED eye made of paper, for the tests of the client: its serial port as pyserial gives it, and the answers of
its console that the client reads (Eye_firmware/OeilTourelle/src/atelier.h; "cadre" and "tourner" in
application.cpp)."""

import threading
import time

from tools.turret_app import eye_frames as ef

ROOM = 0x228000     # its partition "atelier"
SECTOR = 4096
BLOCK = 2048


class PaperEye:
    """Given by EyeConsole._open_link instead of a port. `typed`: the lines it received; `shown`: the animation it
    plays; `kept`: {number: its file}. An `older` one knows none of these commands and says nothing of them."""

    def __init__(self, older=False):
        self.older, self.typed, self.kept, self.shown, self.fit = older, [], {}, None, (100.0, 0.0, 0.0)
        self.turned = 0
        self.out, self.line, self.file, self.wanted, self.given = bytearray(), bytearray(), bytearray(), 0, 0
        self.damage = False       # one byte of what it receives next changes on its way
        self.unplugged = False
        self.ready = threading.Condition()

    # ---- the port
    @property
    def in_waiting(self):
        return len(self.out)

    def read(self, size):
        with self.ready:
            if not self.out and not self.unplugged:
                self.ready.wait(.01)
            if self.unplugged:
                raise OSError("the port is gone")
            data = bytes(self.out[:size])
            del self.out[:size]
            return data

    def write(self, data):
        with self.ready:
            if self.unplugged:
                raise OSError("the port is gone")
            while data:
                if self.wanted:
                    taken, data = data[:self.wanted], data[self.wanted:]
                    self._receive(taken)
                else:
                    line, end, data = data.partition(b"\n")
                    self.line += line
                    if end:
                        text = self.line.decode("utf-8")
                        self.line.clear()
                        self.typed.append(text)
                        self._obey(text.split(" "))
            self.ready.notify_all()

    def close(self):
        pass

    def say(self, text):
        self.out += (text + "\r\n").encode("utf-8")

    # ---- its console
    def room(self):
        return ROOM - sum(-(-len(data) // SECTOR) * SECTOR for data in self.kept.values())

    def _receive(self, data):
        self.file += data
        self.wanted -= len(data)
        while self.given < len(self.file) and (len(self.file) - self.given >= BLOCK or not self.wanted):
            self.out += b"+"
            self.given += BLOCK
        if self.wanted:
            return
        if self.damage:
            self.damage, self.file[-1] = False, self.file[-1] ^ 1
        try:
            self.shown = ef.Packed(bytes(self.file))
            self.say(f"ATELIER OK {self.shown.images} {self.shown.name}")
        except ValueError:
            self.say("ATELIER NON octets abimes")

    def _obey(self, words):
        if self.older or words[0] not in ("atelier", "cadre", "tourner"):
            return
        if words[0] == "tourner":
            if len(words) == 2:
                for _ in range((int(words[1]) - self.turned) % 360 // 90):  # its place in the hole does not change
                    self.fit = (self.fit[0], self.fit[2], -self.fit[1])
                self.turned = int(words[1])
            self.say(f"TOURNE {self.turned}")
            if len(words) == 2:
                self.say("CADRE {:.1f} {:.1f} {:.1f}".format(*self.fit))
        elif words[0] == "cadre":
            if len(words) == 4:
                self.fit = tuple(map(float, words[1:]))
            self.say("CADRE {:.1f} {:.1f} {:.1f}".format(*self.fit))
        elif len(words) == 1:
            self.say(f"ATELIER LISTE {len(self.kept)} {self.room()} {ROOM}")
            for number, data in sorted(self.kept.items()):
                one = ef.Packed(data)
                self.say(f"ATELIER {number} {one.images} {len(data)} {one.name}")
            self.say("ATELIER FIN")
        elif words[1] in ("recevoir", "direct"):
            self.file.clear()
            self.wanted, self.given = int(words[2]), 0
            self.say("ATELIER PRET")
        elif words[1] == "garder":
            self._keep(int(words[2]))
        elif self.kept.pop(int(words[2]), None) is None:
            self.say("ATELIER NON aucune de ce numero")
        else:
            self.say(f"ATELIER EFFACEE {words[2]} {self.room()}")

    def _keep(self, number):
        if self.shown is None:
            self.say("ATELIER NON rien a garder")
        elif len(self.shown.data) > self.room():
            self.say("ATELIER NON plus assez de place")
        else:
            self.kept[number] = self.shown.data
            self.say(f"ATELIER GARDEE {number} {self.room()}")


def until(qt, condition, seconds=10.0):
    """The window lives until this is true; whether it became so."""
    end = time.monotonic() + seconds
    while not condition():
        if time.monotonic() > end:
            return False
        qt.processEvents()
        time.sleep(.001)
    return True
