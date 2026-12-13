"""Regression tests for local files on actual Windows and POSIX filesystems."""

import csv
import io
import json
import os
import subprocess
import sys
import tempfile
import tracemalloc
import unittest
from pathlib import Path
from unittest.mock import patch

from tools import turret
from tools.turret_app import recording
from tools.turret_app.reports import compare_counts, display_lines, summary

from tools.tests.bench_csv import HEADER, ROW


class StorageTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name) / "Mes essais – été"
        self.folder.mkdir()
        self.part = self.folder / "session.part"
        self.out = self.folder / "récupération.csv"

    def test_compact_reader_keeps_all_rows_and_precision(self):
        size = 100_000
        last = "98765.123456789,0,0,101,1,2,3,0,0\n"
        self.part.write_bytes((HEADER + ROW * (size - 1) + last).encode())
        tracemalloc.start()
        try:
            rows = recording.read_recording(self.part)
            peak = tracemalloc.get_traced_memory()[1]
        finally:
            tracemalloc.stop()
        self.assertEqual(len(rows), size)
        self.assertEqual(rows[-1][0], 98765.123456789)
        self.assertEqual(rows[0][1]["heapKb"], 32)
        self.assertEqual(rows[-1][1]["heapKb"], 101)
        self.assertLess(peak, 12 * 1024 * 1024)

    def test_empty_lines_do_not_hide_missing_data(self):
        self.part.write_bytes((HEADER + "\n").encode())
        with self.assertRaisesRegex(ValueError, "no data"):
            recording.read_recording(self.part)
        self.part.write_bytes((HEADER + "\n" + ROW + "\n" + ROW).encode())
        self.assertEqual(len(recording.read_recording(self.part)), 2)

    def test_backup_size_utf8_boundary_and_failed_sync(self):
        path = self.folder / "limite.json"
        overhead = len(json.dumps({"key": ""}, indent=2).encode())
        size = turret.MAX_BACKUP_BYTES - overhead
        value = "é" * (size // 2) + "x" * (size % 2)
        turret.write_backup(path, [{"key": "key", "value": value}])
        self.assertEqual(path.stat().st_size, turret.MAX_BACKUP_BYTES)
        self.assertEqual(turret.read_backup(path), {"key": value})
        before = path.read_bytes()
        with self.assertRaises(ValueError):
            turret.write_backup(path, [{"key": "key", "value": value + "x"}])
        with patch.object(os, "fsync", side_effect=OSError("no space")), self.assertRaises(OSError):
            turret.write_backup(path, [{"key": "a", "value": 1}])
        self.assertEqual(path.read_bytes(), before)
        self.assertEqual(list(self.folder.iterdir()), [path])

    def test_private_formats_and_fixed_report_schema(self):
        samples = [
            "Authorization: Basic marker",
            "Bearer marker",
            "pwd=marker",
            '{"access_token": "marker"}',
            "COOKIE: marker",
            "Api-Key: marker",
            "Mot de passe marker",
            "https://name:marker@example.invalid/",
        ]
        entries = display_lines("\n".join(samples))
        self.assertEqual([line for _, line in entries], ["[…]"] * len(samples))
        self.assertEqual(
            json.loads(summary(entries)),
            {"format": 1, "lines": {"info": len(samples), "warning": 0, "error": 0}},
        )

    def test_full_validation_including_last_column(self):
        # An extra text column is legal but still needs a field in every row.
        header = HEADER.strip() + ",note\n"
        self.part.write_bytes((header + ROW).encode())
        with self.assertRaisesRegex(ValueError, "line 2"):
            recording.read_recording(self.part)

    def test_order_bom_and_multiline_fields(self):
        stream = io.StringIO(newline="")
        writer = csv.writer(stream)
        writer.writerow(["label", *reversed(HEADER.strip().split(","))])
        for i in range(3):
            writer.writerow(["A, B\nC", *reversed(ROW.strip().split(",")[1:]), i])
        self.part.write_bytes(stream.getvalue().encode("utf-8-sig"))
        rows = recording.read_recording(self.part)
        self.assertEqual([r[0] for r in rows], [0, 1, 2])
        self.assertEqual([r[1]["heapKb"] for r in rows], [32] * 3)
        self.assertEqual(rows[1:], [rows[1], rows[2]])
        for bad in (3, -4):
            with self.assertRaises(IndexError):
                _ = rows[bad]

    def test_external_reader_during_json_replacement(self):
        path = self.folder / "Données de l’été.json"
        old = [{"key": "Title", "value": "Déjà vu"}]
        new = [{"key": "Title", "value": "Nouveau"}]
        turret.write_backup(path, old)
        before = path.read_bytes()
        with path.open("rb") as locked:
            if os.name == "nt":
                with self.assertRaises(PermissionError):
                    turret.write_backup(path, new)
                self.assertEqual(path.read_bytes(), before)
            else:
                turret.write_backup(path, new)
                self.assertEqual(turret.read_backup(path), {"Title": "Nouveau"})
            self.assertEqual(locked.read(), before)
            self.assertEqual(list(self.folder.iterdir()), [path])
        turret.write_backup(path, new)
        self.assertEqual(turret.read_backup(path), {"Title": "Nouveau"})

    def test_real_interruption_and_recovery(self):
        # Exit the isolated writer without closing it. The parent verifies the files.
        original = self.folder / "first.csv"
        original.write_bytes(b"old copy")
        script = """
import os, sys
from tools.turret_app.recording import CsvRecording
writer = CsvRecording(sys.argv[1], sys.argv[2].strip().split(","))
for _ in range(13):
    writer.writerow(sys.argv[3].strip().split(","))
os._exit(23)
"""
        result = subprocess.run([sys.executable, "-c", script, str(original), HEADER, ROW], timeout=20)
        self.assertEqual(result.returncode, 23)
        self.assertEqual(original.read_bytes(), b"old copy")
        (part,) = self.folder.glob("*.part")
        before = part.read_bytes()
        self.assertEqual(recording.recover_recording(part, self.out), (13, False))
        self.assertEqual(self.out.read_bytes(), before)
        self.assertEqual(part.read_bytes(), before)
        self.assertEqual(len(recording.read_recording(self.out)), 13)
        with self.assertRaises(FileExistsError):
            recording.recover_recording(part, original)
        self.assertEqual(original.read_bytes(), b"old copy")
        self.assertEqual(set(self.folder.iterdir()), {original, part, self.out})

    def test_torn_last_record_including_incomplete_utf8(self):
        header = HEADER.strip() + ",caption\r\n"
        row = ROW.strip() + ',"Pâté,\nété"\r\n'
        complete = (header + row).encode("utf-8-sig")
        tail = row.encode()
        for i in range(1, len(tail)):
            with self.subTest(length=i):
                content = complete + tail[:i]
                self.part.write_bytes(content)
                dest = self.folder / f"copy-{i}.csv"
                self.assertEqual(recording.recover_recording(self.part, dest), (1, True))
                self.assertEqual(dest.read_bytes(), complete)
                self.assertEqual(self.part.read_bytes(), content)

    def test_corruption_never_publishes_partial_file(self):
        for text in (
            "",
            HEADER,
            HEADER + "1,0",
            HEADER + ROW + "2,0\n",
            HEADER + ROW + "bad\n" + ROW,
            HEADER + ROW + ROW.replace("32", "NaN"),
            HEADER + ROW + '2,0,"oops"x\n',
        ):
            with self.subTest(text=text):
                self.part.write_bytes(text.encode())
                with self.assertRaises((ValueError, csv.Error)):
                    recording.recover_recording(self.part, self.out)
                self.assertEqual(list(self.folder.iterdir()), [self.part])
                self.assertEqual(self.part.read_bytes(), text.encode())

    def test_failed_publication_and_race_never_overwrite(self):
        self.part.write_bytes((HEADER + ROW).encode())
        for method in ("fsync", "link"):
            with patch.object(os, method, side_effect=OSError("denied")), self.assertRaises(OSError):
                recording.recover_recording(self.part, self.out)
            self.assertEqual(list(self.folder.iterdir()), [self.part])
        publish = os.link

        def concurrent_writer(src, dst):
            Path(dst).write_bytes(b"other writer")
            publish(src, dst)

        with patch.object(os, "link", side_effect=concurrent_writer), self.assertRaises(FileExistsError):
            recording.recover_recording(self.part, self.out)
        self.assertEqual(self.out.read_bytes(), b"other writer")
        self.assertEqual(set(self.folder.iterdir()), {self.out, self.part})

    def test_recovery_requires_explicit_extensions(self):
        for src, dest in ((self.part, self.part), (self.out, self.out)):
            with self.assertRaises(ValueError):
                recording.recover_recording(src, dest)

    def test_round_trip_unicode_and_zero_raw_data_in_summary(self):
        first = self.folder / "copie A.json"
        last = self.folder / "copie B.json"
        marker = "Été\t‹Confidentiel› 42"
        rows = [
            {"key": "Text", "value": marker},
            {"key": "Flag", "value": True},
            {"key": "Private", "value": "privé", "secret": True},
            {"key": " StaPassword ", "value": "privé"},
        ]
        turret.write_backup(first, rows)
        turret.write_backup(last, [*rows, {"key": "Order", "value": 3}])
        self.assertEqual(turret.read_backup(first), {"Text": marker, "Flag": True})
        self.assertEqual(compare_counts(turret.read_backup(first), turret.read_backup(last)), (1, 0, 0))
        data = display_lines(
            "warning " + marker + "\nerror " + str(first) + "\n" + last.read_text(encoding="utf-8")
        )
        doc = summary(data)
        self.assertEqual(json.loads(doc), {"format": 1, "lines": {"info": 5, "warning": 1, "error": 1}})
