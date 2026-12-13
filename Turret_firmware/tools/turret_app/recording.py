"""Local CSV validation and staged session recording."""

from __future__ import annotations

import csv
import math
import os
import tempfile
from array import array
from collections.abc import Iterable, Iterator, Sequence
from operator import itemgetter
from pathlib import Path
from typing import TYPE_CHECKING, BinaryIO, overload

if TYPE_CHECKING or __package__:
    from .publish import publish_new
else:
    from publish import publish_new


class CsvRecording:
    """Publish completed, nonempty recordings only. Leave an existing file intact on failure."""

    def __init__(self, path: str | Path, fields: Sequence[str]) -> None:
        self.path = Path(path)
        self._stream = tempfile.NamedTemporaryFile(
            mode="w",
            encoding="utf-8",
            newline="",
            dir=self.path.parent,
            prefix="session-",
            suffix=".part",
            delete=False,
        )
        self._writer = csv.writer(self._stream)
        self._rows = 0
        try:
            self._writer.writerow(fields)
        except BaseException:
            self._discard()
            raise

    def _discard(self) -> None:
        try:
            self._stream.close()
        finally:
            Path(self._stream.name).unlink(missing_ok=True)

    def writerow(self, row: Sequence[object]) -> None:
        try:
            self._writer.writerow(row)
            self._rows += 1
            # Completed rows should survive a process exit even in a short session.
            self._stream.flush()
        except BaseException:
            self._discard()
            raise

    def close(self) -> None:
        if self._stream.closed:
            return
        if not self._rows:
            self._discard()
            return
        try:
            self._stream.flush()
            os.fsync(self._stream.fileno())
            self._stream.close()
            os.replace(self._stream.name, self.path)
        except BaseException:
            self._discard()
            raise


FIELDS = ("time", "hallLeft", "hallRight", "heapKb", "imuX", "imuY", "imuZ", "targets", "framesPerS")
Sample = tuple[float, dict[str, float]]


def _samples(lines: Iterable[str]) -> Iterator[tuple[float, ...]]:
    """Validate whole rows, retaining only the numeric projection used by the reader."""
    reader = csv.reader(lines, strict=True)
    headers = next(reader, [])
    if len(set(headers)) != len(headers) or any(not key.strip() for key in headers):
        raise ValueError("empty or duplicate column in recording")
    if not set(FIELDS).issubset(headers):
        raise ValueError("missing column in recording")
    select = itemgetter(*(headers.index(key) for key in FIELDS))
    previous = -math.inf
    for row in reader:
        if not row:
            continue
        if len(row) != len(headers):
            raise ValueError(f"line {reader.line_num}, incomplete or extra fields")
        try:
            values = tuple(map(float, select(row)))
            if not all(map(math.isfinite, values)):
                raise ValueError
        except ValueError:
            raise ValueError(f"line {reader.line_num}, missing or invalid number") from None
        if values[0] < previous:
            raise ValueError(f"line {reader.line_num}, decreasing timestamp")
        previous = values[0]
        yield values


class Recording(Sequence[Sample]):
    """Contiguous float64 values. Only materialize a mapping for a requested row."""

    def __init__(self, lines: Iterable[str]) -> None:
        self._data = array("d")
        for sample in _samples(lines):
            self._data.extend(sample)
        if not self._data:
            raise ValueError("no data rows")

    def __len__(self) -> int:
        return len(self._data) // len(FIELDS)

    @overload
    def __getitem__(self, index: int) -> Sample: ...
    @overload
    def __getitem__(self, index: slice) -> list[Sample]: ...

    def __getitem__(self, index: int | slice) -> Sample | list[Sample]:
        if isinstance(index, slice):
            return [self[n] for n in range(*index.indices(len(self)))]
        n = range(len(self))[index]
        start = n * len(FIELDS)
        values = self._data[start : start + len(FIELDS)]
        return values[0], dict(zip(FIELDS, values))


def read_recording(path: str | Path) -> Recording:
    """Validate the entire recording before replacing any graph."""
    with open(path, newline="", encoding="utf-8-sig") as file:
        return Recording(file)


class _TornRecord(Exception):
    """The writer stopped before the end of a logical CSV record."""


def _copy_verified(source: BinaryIO, staged: BinaryIO) -> tuple[int, bool]:
    # Preserve original bytes, including quoted newlines, BOM and line endings.
    # Only the CSV parser knows when a complete logical record has been read.
    complete = 0
    count = 0
    truncated = False

    def lines() -> Iterator[str]:
        for number, raw in enumerate(source):
            if not raw.endswith(b"\n"):
                raise _TornRecord
            staged.write(raw)
            yield raw.decode("utf-8" if number else "utf-8-sig")
        if staged.tell() > complete:
            # EOF inside a quoted field, or an otherwise unfinished record.
            raise _TornRecord

    try:
        for _ in _samples(lines()):
            count += 1
            complete = staged.tell()
    except _TornRecord:
        truncated = True
        staged.truncate(complete)
    if not count:
        raise ValueError("no complete data rows")
    return count, truncated


def recover_recording(source: str | Path, destination: str | Path) -> tuple[int, bool]:
    """Recover a private snapshot into a new CSV. Never replace either input."""
    part, target = Path(source), Path(destination)
    if part.suffix.lower() != ".part" or target.suffix.lower() != ".csv":
        raise ValueError("select a .part file and a new .csv name")
    fd, name = tempfile.mkstemp(dir=target.parent)
    staged_path = Path(name)
    moved = False
    try:
        with os.fdopen(fd, "wb") as staged, part.open("rb") as stream:
            result = _copy_verified(stream, staged)
            staged.flush()
            os.fsync(staged.fileno())
        moved = publish_new(staged_path, target)
        return result
    finally:
        if not moved:
            staged_path.unlink(missing_ok=True)
