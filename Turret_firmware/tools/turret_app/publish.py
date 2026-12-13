"""Publish a verified local file only if the new name is available."""

from __future__ import annotations

import ctypes
import errno
import os
import sys
from pathlib import Path


def _rename_new(source: Path, target: Path) -> None:
    """Same directory, no replacement. Never use plain POSIX rename here."""
    if os.name == "nt":
        # Python's Windows rename refuses an existing destination.
        os.rename(source, target)
        return
    if sys.platform != "linux":
        raise OSError(errno.ENOTSUP, "exclusive rename unavailable")
    # Linux renameat2 with RENAME_NOREPLACE is available on e.g. vfat.
    rename = getattr(ctypes.CDLL(None, use_errno=True), "renameat2", None)
    if rename is None:
        raise OSError(errno.ENOTSUP, "exclusive rename unavailable")
    rename.argtypes = (ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint)
    rename.restype = ctypes.c_int
    at_fdcwd, no_replace = -100, 1
    if rename(at_fdcwd, os.fsencode(source), at_fdcwd, os.fsencode(target), no_replace):
        error = ctypes.get_errno()
        raise OSError(error, os.strerror(error), target)


def publish_new(source: Path, target: Path) -> bool:
    """Return whether the staging name was consumed by a rename."""
    try:
        os.link(source, target)
    except OSError as error:
        unavailable = error.errno in (errno.EOPNOTSUPP, errno.ENOSYS, errno.EPERM, errno.EMLINK)
        # ERROR_INVALID_FUNCTION or ERROR_NOT_SUPPORTED on Windows volumes.
        if not unavailable and getattr(error, "winerror", None) not in (1, 50):
            raise
        _rename_new(source, target)
        return True
    return False
