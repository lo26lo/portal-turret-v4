"""Qt form presentation only. Private fields never read a saved value or default."""

from __future__ import annotations

from collections.abc import Callable, Mapping
from typing import Any

from PySide6.QtCore import QLocale, Qt
from PySide6.QtWidgets import (
    QCheckBox,
    QComboBox,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QSpinBox,
    QWidget,
)


def _public_editor(row: Mapping[str, Any]) -> tuple[QWidget, Callable[[], str]]:
    if row.get("options"):
        choice = QComboBox()
        choice.addItems(row["options"])
        choice.setCurrentIndex(int(row["value"]))
        return choice, lambda: str(choice.currentIndex())
    if row["type"] == "bool":
        check = QCheckBox()
        check.setChecked(bool(row["value"]))
        return check, lambda: "true" if check.isChecked() else "false"
    if row["type"] == "int":
        number = QSpinBox()
        number.setRange(int(row.get("min", -1000000)), int(row.get("max", 1000000)))
        number.setValue(int(row["value"]))
        return number, lambda: str(number.value())
    text = QLineEdit(str(row["value"]))
    return text, text.text


def create_form_field(row: Mapping[str, Any], *, private: bool) -> tuple[QWidget, Callable[[], str]]:
    """Return a local widget and a reader for its current text, without a window reference."""
    french = QLocale().language() == QLocale.Language.French
    hint = str(row["key"])
    if private:
        password = QLineEdit()
        password.setEchoMode(QLineEdit.EchoMode.Password)
        password.setPlaceholderText("inchangé" if french else "unchanged")
        editor: QWidget = password
        value_of: Callable[[], str] = password.text
    else:
        editor, value_of = _public_editor(row)
        default = row["options"][row["default"]] if row.get("options") else row["default"]
        hint += f" · par défaut {default}" if french else f" · default {default}"
        if row.get("min") is not None and not row.get("options"):
            hint += f" · {row['min']}…{row['max']}"
    if row.get("reboot"):
        hint += " · au prochain démarrage" if french else " · applied at the next boot"

    caption = QLabel(hint)
    caption.setTextFormat(Qt.TextFormat.PlainText)
    caption.setObjectName("formHint")
    caption.setWordWrap(True)
    editor.setAccessibleName(str(row["key"]))
    container = QWidget()
    layout = QHBoxLayout(container)
    layout.setContentsMargins(0, 0, 0, 0)
    layout.addWidget(editor)
    layout.addWidget(caption, 1)
    return container, value_of
