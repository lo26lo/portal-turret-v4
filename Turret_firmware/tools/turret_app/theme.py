"""Desktop palette shared by Qt and the local plots."""

import pyqtgraph as pg
from PySide6.QtGui import QColor, QPalette

ACCENT = "#e07a10"
BAD = "#d32f2f"
OK = "#2e7d32"


def apply_theme(app):
    """Orange accent on the system palette; dark background if the system is dark."""
    app.setStyle("Fusion")
    palette = app.palette()
    dark = palette.color(QPalette.Window).lightness() < 128
    pg.setConfigOptions(
        antialias=True, background="#1f1f23" if dark else "w", foreground="#ececef" if dark else "k"
    )
    palette.setColor(QPalette.Highlight, QColor(ACCENT))
    # The fixed orange accent needs a dark selection foreground on both themes.
    palette.setColor(QPalette.HighlightedText, QColor("#141414"))
    app.setPalette(palette)
