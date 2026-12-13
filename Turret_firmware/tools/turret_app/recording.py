"""Local CSV validation and staged session recording."""

from __future__ import annotations

import csv
import math
import os
import tempfile
from collections.abc import Sequence
from pathlib import Path


class CsvRecording:
    """Publish completed, nonempty recordings only. Leave an existing file intact on failure."""

    def __init__(self, path: str | Path, fields: Sequence[str]) -> None:
        self.path = Path(path)
        self._stream = tempfile.NamedTemporaryFile(
            mode="w", encoding="utf-8", newline="", dir=self.path.parent, suffix=".part", delete=False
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
            if self._rows % 10 == 0:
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


def read_recording(path: str | Path) -> list[tuple[float, dict[str, float]]]:
    """Parse the entire recording before replacing any graph."""
    fields = ("time", "hallLeft", "hallRight", "heapKb", "imuX", "imuY", "imuZ", "targets", "framesPerS")
    rows: list[tuple[float, dict[str, float]]] = []
    with open(path, newline="", encoding="utf-8-sig") as file:
        reader = csv.DictReader(file, strict=True)
        headers = reader.fieldnames or []
        if len(set(headers)) != len(headers):
            raise ValueError("duplicate column in recording")
        for row in reader:
            if None in row:
                raise ValueError(f"line {reader.line_num}, extra fields")
            values: dict[str, float] = {}
            for key in fields:
                try:
                    values[key] = float(row[key])
                    if not math.isfinite(values[key]):
                        raise ValueError
                except (KeyError, ValueError, TypeError):
                    raise ValueError(f"line {reader.line_num}, missing or invalid {key}") from None
            if rows and values["time"] < rows[-1][0]:
                raise ValueError(f"line {reader.line_num}, decreasing timestamp")
            rows.append((values["time"], values))
    if not rows:
        raise ValueError("no data rows")
    return rows
