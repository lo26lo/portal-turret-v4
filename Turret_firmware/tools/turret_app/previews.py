"""Private, individually tracked audio previews, independent of the player."""

from __future__ import annotations

import os
import re
import stat
import sys
from contextlib import suppress
from pathlib import Path
from uuid import uuid4

_MARKER = re.compile(r"preview-[0-9a-f]{32}\.pending")
_LIMIT = 256


def _regular(path: Path) -> os.stat_result | None:
    info = path.lstat()
    if stat.S_ISREG(info.st_mode) and not getattr(info, "st_reparse_tag", None):
        return info
    return None


def _stamp(path: Path) -> bytes:
    """Bind a retry to the original name, file identity and last written version."""
    info = _regular(path)
    if info is None:
        return b""
    fields = (path.name, info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns)
    return "|".join(map(str, fields)).encode("ascii")


def _remove_original(path: Path, expected: bytes) -> None:
    with suppress(FileNotFoundError):
        if expected and _stamp(path) == expected:
            path.unlink()


class PreviewFiles:
    """Only retry files explicitly marked at close. Other sessions may be active."""

    def __init__(self, folder: Path) -> None:
        self.folder = folder
        self._active: dict[Path, bytes] = {}

    def _check_folder(self) -> None:
        info = self.folder.lstat()
        if not stat.S_ISDIR(info.st_mode) or getattr(info, "st_reparse_tag", None):
            raise OSError("invalid preview directory")
        if sys.platform != "win32" and (info.st_uid != os.getuid() or info.st_mode & 0o077):
            raise OSError("preview directory is not private")

    def create(self, data: bytes) -> Path:
        if not data:
            raise ValueError("empty audio preview")
        self.folder.mkdir(mode=0o700, parents=True, exist_ok=True)
        self._check_folder()
        self.retry()
        path = self.folder / f"preview-{uuid4().hex}.mp3"
        stream = path.open("xb")
        try:
            with stream:
                if stream.write(data) != len(data):
                    raise OSError("incomplete audio preview")
            self._active[path] = _stamp(path)
        except BaseException:
            path.unlink(missing_ok=True)
            raise
        return path

    def cleanup(self) -> None:
        """Retry later if a separate player still has the file open on Windows."""
        try:
            self._check_folder()
        except OSError:
            return
        for path, stamp in list(self._active.items()):
            try:
                _remove_original(path, stamp)
            except OSError:
                try:
                    with path.with_suffix(".pending").open("xb") as queue:
                        queue.write(stamp)
                except OSError:
                    continue
            del self._active[path]

    def _retry_one(self, marker: Path) -> None:
        if not _MARKER.fullmatch(marker.name) or _regular(marker) is None:
            return
        with marker.open("rb") as stream:
            stamp = stream.read(_LIMIT + 1)
        # No path is ever taken from the marker contents.
        path = marker.with_suffix(".mp3")
        fields = stamp.split(b"|")
        if (
            len(stamp) > _LIMIT
            or len(fields) != 6
            or fields[0] != path.name.encode("ascii")
            or not all(field.isdigit() for field in fields[1:])
        ):
            return
        _remove_original(path, stamp)
        marker.unlink(missing_ok=True)

    def retry(self) -> None:
        """The application must remain usable when the cache is missing or locked."""
        with suppress(OSError):
            self._check_folder()
            for marker in self.folder.glob("*.pending"):
                with suppress(OSError):
                    self._retry_one(marker)
