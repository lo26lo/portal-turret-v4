"""AMOLED eye section of the OLED tab: where a .bin goes, the guards before flashing, esptool's progress."""

import os
import tempfile
import unittest
from unittest import mock

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtWidgets import QApplication

from tools.turret_app import amoled_eye
from tools.turret_app.amoled_eye import AmoledEyeBox, EyeFlasher, esptool_args, flash_address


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

    def test_console_and_eyelink(self):
        self.box.port.setCurrentIndex(1)
        with mock.patch.object(self.box.console, "send") as send:
            self.box.send("entree radar")
            self.box.send("")
            send.assert_called_once_with("COM7", "entree radar", 1.5)
            from PySide6.QtWidgets import QPushButton
            buttons = {b.text(): b for b in self.box.findChildren(QPushButton)}
            buttons["Speed test"].click()  # the bench answers slowly
            send.assert_called_with("COM7", "banc", 4.0)
            buttons["Sound"].click()
            send.assert_called_with("COM7", "son", 1.5)
            self.box.volume.setValue(15)
            self.box.volume.editingFinished.emit()
            send.assert_called_with("COM7", "volume 15", 1.5)
        self.box.load_settings({"EyeLink": False})
        self.assertTrue(self.box.link.isEnabled())
        self.box.link.click()
        self.assertEqual(self.saved, [{"EyeLink": "true"}])
        self.box.load_settings({})  # an older turret firmware
        self.assertFalse(self.box.link.isEnabled())

    def test_console_answer_on_a_missing_port(self):
        answers = []
        self.box.console.answer.connect(answers.append)
        self.box.console._run("COM_NOWHERE", "etat", 0.1)
        self.assertTrue(answers[0].startswith("> etat\nCOM_NOWHERE:"))


if __name__ == "__main__":
    unittest.main()
