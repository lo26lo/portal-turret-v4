"""AMOLED eye section of the OLED tab: where a .bin goes, the guards before flashing, esptool's progress,
the console kept open (without restarting the eye), its live stats and the --eye automation."""

import os
import tempfile
import unittest
from unittest import mock

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtWidgets import QApplication

from tools.turret_app import amoled_eye
from tools.turret_app.amoled_eye import AmoledEyeBox, EyeConsole, EyeFlasher, EyeStats, esptool_args, flash_address

# An answer of the eye's "etat" (firmware of 01.01.2027), as it prints it.
ETAT = """GPIO1 RX=1 (1 DMA, 2 RMT) OK=0 rejets=0 pertes=0 reprises=0
Audio pret | 54/54 pistes | 3112000 octets | 0 rejets | volume 32/100
SD montee, 56 entrees.
Suivi images/s=35.7 intervalleMax=28 ms intervalles>50ms=1
Rendu 76 images : preparation 421 us, dessin et envoi 26326 us par image
Ecran QSPI 40 MHz, envoi continu, disque seul 252 images
Memoire interne libre 82664 o (plus grand bloc 39924), clips interne + avance interne, verre PSRAM
Entree=radar miroir=0 tramesRadar=0 invalides=0 imagesSuivi=1290
Suivi=1 test=0 X=-120 Y=850 age=27932 ms humeur=2
Mode=3 clip=22 lum=120 PSRAM=8388608 tours=2
Aucune trame de couleurs recue""".splitlines()


class StatsTests(unittest.TestCase):
    def test_every_line_of_etat_is_read(self):
        stats = EyeStats()
        self.assertTrue(all(stats.feed(line, 10.0) for line in ETAT))
        self.assertFalse(stats.feed("Banc disque seul, suivi : un coeur 23782 us, deux coeurs 26090 us", 10.0))
        self.assertFalse(stats.feed("Sauvegarde OK", 10.0))
        self.assertIsNone(stats.fps)  # the first answer has no time base
        self.assertEqual(stats.shown["frame"], "26.7 ms (draw + send 26.3, prep 0.4)")
        self.assertEqual(stats.shown["tracking"], "35.7 (worst gap 28 ms)")
        self.assertEqual(stats.shown["screen"], "QSPI 40 MHz, continu")
        self.assertEqual(stats.shown["memory"], "81 KB free (block 39 KB), glass PSRAM")
        self.assertEqual(stats.shown["mode"], "loop, clip 22, brightness 120")
        self.assertEqual(stats.shown["target"], "X -120  Y 850, mood 2")

    def test_panel_followed_by_a_newer_eye_firmware(self):
        line = ("Ecran QSPI 40 MHz, envoi continu, dalle 59.1 Hz, synchro {} : 118 images en 119 balayages (3 identiques,"
                " {} libres, {} coutures), 9.0 bandes sur 14, ecriture 12820 us")
        stats = EyeStats()
        self.assertTrue(stats.feed(line.format(1, 0, 0), 1.0))
        self.assertEqual(stats.shown["screen"], "QSPI 40 MHz, continu")
        self.assertEqual(stats.shown["sync"], "118 in 119 scans (59.1 Hz), 0 torn, 9.0/14 bands, 12.8 ms")
        stats.feed(line.format(1, 7, 2), 2.0)
        self.assertEqual(stats.shown["sync"], "118 in 119 scans (59.1 Hz), 2 torn, 7 too slow, 9.0/14 bands, 12.8 ms")
        stats.feed(line.format(0, 118, 0), 3.0)
        self.assertEqual(stats.shown["sync"], "118 in 119 scans (59.1 Hz), not followed, 9.0/14 bands, 12.8 ms")
        older = EyeStats()
        older.feed(ETAT[5], 1.0)
        self.assertNotIn("sync", older.shown)

    def test_frames_per_second_from_two_answers(self):
        stats = EyeStats()
        stats.feed("Rendu 5 images : preparation 0 us, dessin et envoi 30000 us par image", 100.0)
        stats.feed("Rendu 76 images : preparation 421 us, dessin et envoi 26326 us par image", 102.0)
        self.assertAlmostEqual(stats.fps, 38.0)
        self.assertEqual(stats.shown["fps"], "38.0")
        stats.feed("Rendu 0 images : preparation 0 us, dessin et envoi 0 us par image", 104.0)  # a still image
        self.assertEqual(stats.shown["fps"], "0.0")
        self.assertEqual(stats.shown["frame"], "26.7 ms (draw + send 26.3, prep 0.4)")  # the last one known


class ConsoleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = QApplication.instance() or QApplication([])

    def test_the_port_opens_with_dtr_and_rts_released(self):
        steps = []

        class Port:
            def __setattr__(self, name, value):
                steps.append(name if name in ("dtr", "rts") else "set")
                object.__setattr__(self, name, value)

            def open(self):
                steps.append("open")

        with mock.patch("serial.Serial", Port):
            EyeConsole._open_link("COM7")
        self.assertEqual(steps[-3:], ["dtr", "rts", "open"])  # released before opening: no restart

    def test_lines_across_reads_and_a_port_that_comes_back(self):
        console = EyeConsole()
        lines, states = [], []
        console.line.connect(lines.append)
        console.state.connect(lambda ok, message: states.append(ok))
        chunks = [b"Rendu 1 images : pre", b"paration 0 us\r\n\r\nSuivi", OSError("gone"), b"=1\n"]

        class Link:
            in_waiting = 0

            def read(self, size):
                chunk = chunks.pop(0)
                if isinstance(chunk, Exception):
                    raise chunk
                if not chunks:
                    console.wanted = False
                return chunk

            def close(self):
                pass

        console.wanted = True
        with mock.patch.object(EyeConsole, "_open_link", return_value=Link()), mock.patch("time.sleep"):
            console._run("COM7")
        # The half line read before the port went away is dropped, not glued to the next one.
        self.assertEqual(lines, ["Rendu 1 images : preparation 0 us", "=1"])
        self.assertEqual(states, [True, False, True])

    def test_a_missing_port_is_said_once_and_retried(self):
        console = EyeConsole()
        states = []
        console.state.connect(lambda ok, message: states.append((ok, message)))
        tries = []

        def missing(port):
            tries.append(port)
            if len(tries) == 3:
                console.wanted = False
            raise OSError("could not open port")

        console.wanted = True
        with mock.patch.object(EyeConsole, "_open_link", side_effect=missing), mock.patch("time.sleep"):
            console._run("COM_NOWHERE")
        self.assertEqual(len(tries), 3)
        self.assertEqual(states, [(False, "COM_NOWHERE: could not open port")])
        self.assertFalse(console.send("etat"))  # not open


def image(merged):
    data = bytearray(0x9000)
    data[0] = 0xE9
    if merged:
        data[0x8000:0x8002] = b"\xAA\x50"
    return bytes(data)


class FlashAddressTests(unittest.TestCase):
    def test_merged_application_or_nothing(self):
        self.assertEqual(flash_address(image(True)), 0x0)
        self.assertEqual(flash_address(image(False)), 0x10000)
        self.assertEqual(flash_address(b"\xE9" + bytes(100)), 0x10000)  # a small application
        self.assertIsNone(flash_address(b"PK\x03\x04"))  # a zip, not a firmware
        self.assertIsNone(flash_address(b""))
        self.assertEqual(esptool_args("COM7", "eye.bin", 0x10000),
                         ["--chip", "esp32s3", "--port", "COM7", "--baud", "921600", "write-flash", "0x10000",
                          "eye.bin"])


class FlasherTests(unittest.TestCase):
    def test_progress_and_lines_come_from_the_esptool_logger(self):
        import esptool
        from esptool.logger import log

        def fake_main(argv):
            log.print("Connected to ESP32-S3")
            log.progress_bar(5, 10)
            log.warning("slow")
            raise SystemExit(0)

        flasher = EyeFlasher()
        lines, progress, done = [], [], []
        flasher.line.connect(lines.append)
        flasher.progress.connect(progress.append)
        flasher.finished.connect(lambda ok, message: done.append((ok, message)))
        before = esptool.logger.EspLog.instance
        with mock.patch.object(esptool, "main", fake_main):
            flasher._run("COM7", "eye.bin", 0x0)
        self.assertIs(esptool.logger.EspLog.instance, before)  # esptool's own logger is back
        self.assertEqual(lines, ["Connected to ESP32-S3", "Warning: slow"])
        self.assertEqual(progress, [50, 100])
        self.assertEqual(done, [(True, "flashed: the eye restarts")])

    def test_a_failure_is_reported(self):
        import esptool
        flasher = EyeFlasher()
        done = []
        flasher.finished.connect(lambda ok, message: done.append((ok, message)))
        with mock.patch.object(esptool, "main", side_effect=esptool.FatalError("Failed to connect to ESP32-S3")):
            flasher._run("COM7", "eye.bin", 0x0)
        self.assertEqual(done, [(False, "Failed to connect to ESP32-S3")])


class AmoledEyeBoxTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = QApplication.instance() or QApplication([])

    def setUp(self):
        ports = [("COM3", "turret"), ("COM7", "eye")]
        patcher = mock.patch.object(amoled_eye, "list_serial_ports", return_value=ports)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.asked = []
        self.answer = True
        self.box = AmoledEyeBox(confirm=lambda text: self.asked.append(text) or self.answer)
        self.addCleanup(self.box.close)
        self.box.turret_port = lambda: "COM3"
        self.saved = []
        self.box.save.connect(self.saved.append)
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = os.path.join(folder.name, "oeil-1.3.bin")
        with open(self.path, "wb") as out:
            out.write(image(True))

    def test_file_is_read_and_the_turret_port_refused(self):
        self.box.set_file(self.path)
        self.assertIn("whole image, at 0x0", self.box.file_label.text())
        self.box.port.setCurrentIndex(0)  # COM3: the turret
        with mock.patch.object(self.box.flasher, "start") as start:
            self.box.flash()
            start.assert_not_called()
        self.assertIn("turret's port", self.box.output.toPlainText())
        self.assertEqual(self.asked, [])

    def test_flash_asks_first_then_starts(self):
        self.box.set_file(self.path)
        self.box.port.setCurrentIndex(1)  # COM7: the eye
        self.answer = False
        with mock.patch.object(self.box.flasher, "start") as start:
            self.box.flash()
            start.assert_not_called()
            self.assertIn("unplug J14", self.asked[-1])
            self.answer = True
            self.box.flash()
            start.assert_called_once_with("COM7", self.path, 0x0)
        self.assertFalse(self.box.flash_button.isEnabled())
        self.box.flash_done(False, "Failed to connect")
        self.assertTrue(self.box.flash_button.isEnabled())
        self.assertIn("hold BOOT", self.box.output.toPlainText())

    def test_not_a_firmware_and_no_file(self):
        self.box.port.setCurrentIndex(1)
        self.box.flash()
        self.assertIn("Choose the eye firmware", self.box.output.toPlainText())
        with open(self.path, "wb") as out:
            out.write(b"PK\x03\x04 a zip")
        self.box.set_file(self.path)
        self.assertIn("not an ESP32 firmware", self.box.file_label.text())

    def open_console(self):
        """The console as if open on COM7, its writes recorded."""
        self.box.port.setCurrentIndex(1)
        self.box.console.port, self.box.console.wanted, self.box.console.link = "COM7", True, object()
        self.addCleanup(setattr, self.box.console, "link", None)
        sent = []
        patcher = mock.patch.object(self.box.console, "send", side_effect=lambda text: sent.append(text) or True)
        patcher.start()
        self.addCleanup(patcher.stop)
        return sent

    def test_console_and_eyelink(self):
        sent = self.open_console()
        self.box.send("entree radar")
        self.box.send("")
        from PySide6.QtWidgets import QPushButton
        buttons = {b.text(): b for b in self.box.findChildren(QPushButton)}
        buttons["Speed test"].click()
        buttons["Sound"].click()
        self.box.volume.setValue(15)
        self.box.volume.editingFinished.emit()
        self.assertEqual(sent, ["entree radar", "banc", "son", "volume 15"])
        self.box.load_settings({"EyeLink": False})
        self.assertTrue(self.box.link.isEnabled())
        self.box.link.click()
        self.assertEqual(self.saved, [{"EyeLink": "true"}])
        self.box.load_settings({})  # an older turret firmware
        self.assertFalse(self.box.link.isEnabled())

    def test_a_command_opens_the_console_first(self):
        self.box.port.setCurrentIndex(1)
        with mock.patch.object(self.box.console, "open") as opened, \
                mock.patch.object(self.box.console, "send", return_value=True) as send:
            self.box.send("etat")
            opened.assert_called_once_with("COM7")
            send.assert_not_called()
            self.assertEqual(self.box.pending, ["etat"])
            self.box.console.port, self.box.console.link = "COM7", object()  # now open
            self.addCleanup(setattr, self.box.console, "link", None)
            self.box.on_state(True, "connected to COM7")
            send.assert_called_once_with("etat")
        self.assertEqual(self.box.pending, [])
        self.assertEqual(self.box.link_state.text(), "connected to COM7")
        self.box.port.setCurrentIndex(0)  # the turret's port is refused here too
        with mock.patch.object(self.box.console, "open") as opened:
            self.box.connect_button.click()
            opened.assert_not_called()
        self.assertFalse(self.box.connect_button.isChecked())

    def test_etat_goes_to_the_tiles_and_benches_to_their_box(self):
        self.open_console()
        with mock.patch("time.monotonic", side_effect=[100.0, 102.0]):
            self.box.on_line("Rendu 5 images : preparation 0 us, dessin et envoi 30000 us par image")
            self.box.on_line("Rendu 76 images : preparation 421 us, dessin et envoi 26326 us par image")
        self.assertEqual(self.box.tiles.values["fps"].text(), "38.0")
        for line in ETAT:
            if not line.startswith("Rendu"):
                self.box.on_line(line)
        self.assertEqual(self.box.tiles.values["mode"].text(), "loop, clip 22, brightness 120")
        self.assertNotIn("Rendu", self.box.output.toPlainText())  # polled: in the tiles only
        self.box.on_line("COMPO moteur=compositeur mhz=40 dessin2_us=32260 ips=27.03")
        self.assertIn("ips=27.03", self.box.benches.toPlainText())
        self.box.live.setChecked(False)
        self.box.on_line(ETAT[5])  # "etat" asked by hand: shown as well
        self.assertIn("Ecran QSPI", self.box.output.toPlainText())

    def test_polling_asks_etat_while_connected(self):
        sent = self.open_console()
        self.box.update_polling()
        self.assertTrue(self.box.poll_timer.isActive())
        self.assertEqual(self.box.poll_timer.interval(), 2000)
        self.box.poll()
        self.assertEqual(sent, ["etat"])
        self.box.live.setChecked(False)
        self.assertFalse(self.box.poll_timer.isActive())

    def test_flashing_gives_the_port_back_then_reconnects(self):
        self.open_console()
        self.box.set_file(self.path)
        with mock.patch.object(self.box.flasher, "start") as start, \
                mock.patch.object(self.box.console, "close") as close:
            self.box.flash()
            close.assert_called()
            start.assert_called_once_with("COM7", self.path, 0x0)
        self.assertTrue(self.box.reconnect_after_flash)
        with mock.patch.object(amoled_eye.QTimer, "singleShot") as later:
            self.box.flash_done(True, "flashed: the eye restarts")
            later.assert_called_once()
        self.assertFalse(self.box.reconnect_after_flash)

    def test_drive_sends_whole_lines_of_the_command_file(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        commands, log = os.path.join(folder.name, "commandes.txt"), os.path.join(folder.name, "console.log")
        with open(commands, "w") as out:
            out.write("banc\n")  # already there: not replayed
        with mock.patch.object(self.box.console, "open") as opened:
            self.box.drive("COM9", log, commands)
            opened.assert_called_once_with("COM9")
        self.addCleanup(self.box.log.close)
        self.box.console.port, self.box.console.link = "COM9", object()
        self.addCleanup(setattr, self.box.console, "link", None)
        with open(commands, "a") as out:
            out.write("compo banc\n!live 0\n!release\netat")  # the last line is not whole yet
        with mock.patch.object(self.box.console, "send", return_value=True) as send, \
                mock.patch.object(self.box.console, "close") as close:
            self.box.read_commands()
            send.assert_called_once_with("compo banc")
            close.assert_called()
        self.assertFalse(self.box.live.isChecked())
        self.assertFalse(self.box.connect_button.isChecked())
        self.box.log.flush()
        with open(log, encoding="utf-8") as source:
            text = source.read()
        self.assertIn("! compo banc", text)
        self.assertIn("> compo banc", text)
        self.assertIn("! !release", text)


if __name__ == "__main__":
    unittest.main()
