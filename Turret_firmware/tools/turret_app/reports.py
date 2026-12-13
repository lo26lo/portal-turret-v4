"""Offline summaries. Exports are built from fixed labels and counts only."""

from __future__ import annotations

import json
import re
from collections import Counter
from collections.abc import Mapping
from datetime import datetime

MAX_LINES = 4096
_LEVELS = ("info", "warning", "error")
_ERROR = re.compile(r"\b(error|erreur|failed|failure|fatal|exception|refused|échec|refusé)\b", re.I)
_WARNING = re.compile(r"\b(warn(?:ing)?|avertissement|attention|timeout|offline)\b", re.I)
_SENSITIVE = re.compile(
    r"password|mot de passe|passphrase|secret|api[_ -]?key|"
    r"""(?:authorization|token|pwd|cookie)["']?\s*[:=]|"""
    r"\b(?:basic|bearer)\s+\S+|://[^/\s]+:[^/\s]+@|\bset\s+\S+\s+.",
    re.I,
)


def backup_name() -> str:
    """Keep the established JSON format and suggest a distinct dated copy."""
    return datetime.now().strftime("turret-settings-%Y%m%d-%H%M%S-%f.json")


def compare_counts(before: Mapping[str, object], after: Mapping[str, object]) -> tuple[int, int, int]:
    """Never display a field name or value from either input."""
    changed = sum(
        type(before[k]) is not type(after[k]) or before[k] != after[k] for k in before.keys() & after.keys()
    )
    return len(after.keys() - before.keys()), len(before.keys() - after.keys()), changed


def severity(line: str) -> str:
    if _ERROR.search(line):
        return "error"
    if _WARNING.search(line):
        return "warning"
    return "info"


def mask_line(line: str) -> str:
    return "[…]" if _SENSITIVE.search(line) else line


def display_lines(text: str) -> list[tuple[str, str]]:
    """Mask familiar credential formats for display. Never export even this text."""
    return [(severity(line), mask_line(line)) for line in text.splitlines()[-MAX_LINES:]]


def summary(entries: list[tuple[str, str]]) -> bytes:
    counts = Counter(level for level, _ in entries)
    document = {"format": 1, "lines": {level: counts[level] for level in _LEVELS}}
    return (json.dumps(document, indent=2) + "\n").encode("utf-8")
