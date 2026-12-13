"""Confidentiality and no-overwrite checks, entirely in private temporary folders."""

from __future__ import annotations

import errno
import os
import sys
import tempfile
import unittest
from contextlib import contextmanager
from pathlib import Path
from unittest.mock import Mock, patch

from tools.tests.bench_csv import HEADER, ROW
from tools.turret_app import publish, recording
from tools.turret_app.previews import PreviewFiles
from tools.turret_app.worker import Poller


@contextmanager
def locked_file(locked):
    unlink = Path.unlink

    def guarded(path, *args, **kwargs):
        if path == locked:
            raise PermissionError("reader still open")
        unlink(path, *args, **kwargs)

    with patch.object(Path, "unlink", guarded):
        yield


class PreviewTests(unittest.TestCase):
    def setUp(self):
        sandbox = tempfile.TemporaryDirectory()
        self.addCleanup(sandbox.cleanup)
        self.root = Path(sandbox.name) / "Musique privée"
        self.cache = PreviewFiles(self.root)
        self.audio = self.cache.create(b"sound from session 1")
        self.marker = self.audio.with_suffix(".pending")

    def queue(self):
        with locked_file(self.audio):
            self.cache.cleanup()
        self.assertTrue(self.audio.is_file())
        self.assertTrue(self.marker.is_file())
        self.assertNotIn(b"sound from", self.marker.read_bytes())

    def test_session_isolation_and_retry(self):
        other = PreviewFiles(self.root)
        second = other.create(b"unrelated session")
        witness = self.root / "preview-00000000000000000000000000000000.mp3"
        witness.write_bytes(b"do not touch")
        self.queue()
        with locked_file(self.audio):
            Poller.for_desktop(Mock(), self.root)
        self.assertTrue(self.marker.exists())
        Poller.for_desktop(Mock(), self.root)
        self.assertFalse(self.audio.exists())
        self.assertFalse(self.marker.exists())
        self.assertEqual(second.read_bytes(), b"unrelated session")
        other.cleanup()
        self.assertEqual(list(self.root.iterdir()), [witness])
        self.assertEqual(witness.read_bytes(), b"do not touch")

    def test_retry_before_next_playback(self):
        self.queue()
        new = self.cache.create(b"sound from session 2")
        self.assertEqual(list(self.root.iterdir()), [new])
        self.cache.cleanup()
        self.cache.cleanup()
        self.assertFalse(new.exists())

    def test_modified_and_replaced_previews_are_not_deleted(self):
        other = self.cache.create(b"old")
        self.queue()
        self.assertFalse(other.exists())
        self.audio.write_bytes(b"replacement")
        self.cache.retry()
        self.assertEqual(self.audio.read_bytes(), b"replacement")
        self.assertFalse(self.marker.exists())
        second = self.cache.create(b"first")
        witness = self.root / "new"
        witness.write_bytes(b"other")
        os.replace(witness, second)
        self.cache.cleanup()
        self.assertEqual(second.read_bytes(), b"other")

    def test_unknown_files_and_invalid_markers_survive(self):
        self.queue()
        witness = self.root.parent / "independent.mp3"
        witness.write_bytes(b"private")
        user_marker = self.root / "other.pending"
        user_marker.write_bytes(b"fixture")
        self.marker.write_bytes(b"../independent.mp3")
        self.cache.retry()
        self.assertEqual(user_marker.read_bytes(), b"fixture")
        self.assertEqual(witness.read_bytes(), b"private")
        self.assertTrue(self.audio.exists())
        self.assertTrue(self.marker.exists())
        second = self.cache.create(b"new audio")
        collision = second.with_suffix(".pending")
        collision.write_bytes(b"existing file")
        with locked_file(second):
            self.cache.cleanup()
        self.assertEqual(collision.read_bytes(), b"existing file")
        self.assertEqual(self.marker.read_bytes(), b"../independent.mp3")

    def test_replaced_by_directory_or_missing(self):
        other = self.cache.create(b"other")
        other.unlink()
        self.queue()
        self.audio.unlink()
        self.audio.mkdir()
        witness = self.audio / "document"
        witness.write_bytes(b"safe")
        self.cache.retry()
        self.assertEqual(witness.read_bytes(), b"safe")
        self.assertFalse(self.marker.exists())

    def test_redirected_cache_is_rejected(self):
        self.cache.cleanup()
        outside = self.root.parent / "unrelated"
        outside.mkdir()
        redirected = self.root.parent / "redirect"
        try:
            redirected.symlink_to(outside, target_is_directory=True)
        except OSError:
            # Windows runners can lack the privilege to create a symlink.
            redirected.write_bytes(b"not a directory")
        store = PreviewFiles(redirected)
        store.retry()
        store.cleanup()
        with self.assertRaises(OSError):
            store.create(b"test")
        self.assertEqual(list(outside.iterdir()), [])

    def test_unwritable_and_empty_preview(self):
        with self.assertRaises(ValueError):
            self.cache.create(b"")
        with patch("pathlib.Path.open", return_value=Mock()) as open_file:
            # A short write must not be advertised as a usable audio file.
            stream = open_file.return_value
            stream.__enter__ = Mock(return_value=stream)
            stream.__exit__ = Mock(return_value=False)
            stream.write.return_value = 0
            with self.assertRaises(OSError):
                self.cache.create(b"unwritten")
        self.assertEqual(list(self.root.iterdir()), [self.audio])

    @unittest.skipUnless(os.name == "posix", "POSIX permission bits")
    def test_public_cache_is_rejected(self):
        self.root.chmod(0o755)
        try:
            with self.assertRaises(OSError):
                self.cache.create(b"private")
            self.cache.cleanup()
            self.assertTrue(self.audio.exists())
        finally:
            self.root.chmod(0o700)


class PublicationTests(unittest.TestCase):
    def setUp(self):
        sandbox = tempfile.TemporaryDirectory()
        self.addCleanup(sandbox.cleanup)
        self.source = Path(sandbox.name) / "été.part"
        self.content = (HEADER + ROW * 7).encode()
        self.source.write_bytes(self.content)
        self.out = self.source.with_name("récupération.csv")

    @staticmethod
    def unsupported(*_):
        raise OSError(errno.EOPNOTSUPP, "hard links unavailable")

    def test_system_rename_without_hard_links(self):
        with patch.object(os, "link", side_effect=self.unsupported):
            self.assertEqual(recording.recover_recording(self.source, self.out), (7, False))
            with self.assertRaises(FileExistsError):
                recording.recover_recording(self.source, self.out)
        self.assertEqual(self.source.read_bytes(), self.content)
        self.assertEqual(self.out.read_bytes(), self.content)
        self.assertEqual(set(self.source.parent.iterdir()), {self.source, self.out})

    def test_concurrent_creation_does_not_get_overwritten(self):
        def racing_writer(*args):
            self.out.write_bytes(b"concurrent writer")
            self.unsupported()

        with patch.object(os, "link", side_effect=racing_writer), self.assertRaises(FileExistsError):
            recording.recover_recording(self.source, self.out)
        self.assertEqual(self.out.read_bytes(), b"concurrent writer")
        self.assertEqual(self.source.read_bytes(), self.content)
        self.assertEqual(set(self.source.parent.iterdir()), {self.source, self.out})

    def test_both_methods_unavailable(self):
        with (
            patch.object(os, "link", side_effect=self.unsupported),
            patch.object(publish, "_rename_new", side_effect=OSError(errno.ENOTSUP, "no rename")),
            self.assertRaises(OSError),
        ):
            recording.recover_recording(self.source, self.out)
        self.assertEqual(self.source.read_bytes(), self.content)
        self.assertEqual(list(self.source.parent.iterdir()), [self.source])

    def test_other_errors_do_not_trigger_rename(self):
        for code in (errno.EIO, errno.ENOSPC, errno.EACCES, errno.EEXIST):
            with (
                patch.object(os, "link", side_effect=OSError(code, "failure")),
                patch.object(publish, "_rename_new") as fallback,
                self.assertRaises(OSError),
            ):
                recording.recover_recording(self.source, self.out)
            fallback.assert_not_called()
            self.assertEqual(list(self.source.parent.iterdir()), [self.source])

    @unittest.skipUnless(sys.platform == "linux", "Linux C library")
    def test_old_libc_fails_closed(self):
        with (
            patch.object(os, "link", side_effect=self.unsupported),
            patch.object(publish.ctypes, "CDLL", return_value=object()),
            self.assertRaises(OSError),
        ):
            recording.recover_recording(self.source, self.out)
        self.assertFalse(self.out.exists())
        self.assertEqual(self.source.read_bytes(), self.content)
