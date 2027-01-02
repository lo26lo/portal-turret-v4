"""Shared desktop colour roles and spacing. No Qt, plotting or application imports."""

from dataclasses import dataclass

ACCENT = "#e07a10"
ON_ACCENT = "#141414"


@dataclass(frozen=True)
class Colors:
    window: str
    surface: str
    raised: str
    text: str
    muted: str
    border: str
    edge: str
    hover: str
    focus: str
    active: str
    warning: str
    error: str


LIGHT = Colors(
    window="#f1f3f6", surface="#ffffff", raised="#f7f8fa",
    text="#1b2534", muted="#526175", border="#d5dce5", edge="#8591a1",
    hover="#e9edf3", focus="#a84300", active="#fff0db", warning="#8c5000", error="#b02c3a",
)
DARK = Colors(
    window="#15161a", surface="#1f1f23", raised="#27292f",
    text="#f1f2f5", muted="#b3bbca", border="#3b3e47", edge="#747e91",
    hover="#353943", focus="#ffb15b", active="#48301c", warning="#ffbf65", error="#ff919d",
)


def stylesheet(c: Colors, compact: bool) -> str:
    """Use the system font and native indicators. Compact mode changes only spacing."""
    y, x = (3, 7) if compact else (6, 11)
    return f"""
    QMainWindow, QTabWidget::pane {{ background: {c.window}; }}
    QTabWidget::pane {{ border: 1px solid {c.border}; border-radius: 8px; }}
    QTabBar::tab {{
        /* Leave room for the corner button's 16px icon even at small font sizes. */
        color: {c.muted}; min-height: 16px; padding: {y + 3}px {x}px;
        border: 0; border-bottom: 3px solid transparent;
    }}
    QTabBar::tab:hover {{ background: {c.hover}; color: {c.text}; }}
    QTabBar::tab:selected {{
        background: {c.surface}; color: {c.text}; border-bottom-color: {ACCENT};
    }}
    QTabBar::tab:selected:focus {{ background: {c.active}; color: {c.focus}; }}
    QGroupBox {{
        background: {c.surface}; border: 1px solid {c.border}; border-radius: 8px;
        margin-top: 0.65em; padding: 0.65em {y}px {y}px;
    }}
    QGroupBox::title {{
        subcontrol-origin: margin; subcontrol-position: top left;
        left: 10px; padding: 0 5px; color: {c.text}; font-weight: 600;
    }}
    QPushButton, QToolButton#appearance, QLineEdit {{
        background: {c.surface}; color: {c.text};
        border: 1px solid {c.edge}; border-radius: 5px; padding: {y}px {x}px;
    }}
    QLineEdit {{ placeholder-text-color: {c.muted}; }}
    QComboBox, QAbstractSpinBox {{ padding: {y - 1}px 22px {y - 1}px {x - 1}px; }}
    QAbstractSpinBox QLineEdit, QComboBox QLineEdit {{
        padding: 0; background: transparent; border: none;
    }}
    QPushButton:hover, QToolButton#appearance:hover {{ background: {c.hover}; }}
    QPushButton:pressed, QPushButton:checked, QToolButton#appearance:pressed {{
        color: {c.focus}; background: {c.active}; border-color: {c.focus};
    }}
    QPlainTextEdit, QTextEdit, QTreeWidget, QListWidget, QTableWidget {{
        color: {c.text}; background: {c.surface}; alternate-background-color: {c.raised};
        border: 1px solid {c.edge}; border-radius: 6px; padding: {y}px;
    }}
    QHeaderView::section {{
        color: {c.muted}; background: {c.raised}; font-weight: 600;
        border: none; border-bottom: 1px solid {c.border}; padding: {y}px {x}px;
    }}
    QCheckBox {{ spacing: 6px; padding: {y}px 0; }}
    QPushButton:focus, QToolButton#appearance:focus, QLineEdit:focus,
    QPlainTextEdit:focus, QTextEdit:focus, QTreeWidget:focus,
    QListWidget:focus, QTableWidget:focus {{ border-color: {c.focus}; }}
    QPushButton:disabled, QToolButton#appearance:disabled, QLineEdit:disabled {{
        background: {c.window}; color: {c.muted}; border-color: {c.border};
    }}
    QToolButton#appearance {{ padding-right: 18px; }}
    QMenu {{ background: {c.surface}; color: {c.text}; border: 1px solid {c.border}; padding: 4px; }}
    QMenu::item {{ padding: {y + 1}px 20px {y + 1}px 26px; border-radius: 4px; }}
    QMenu::item:selected {{ color: {c.focus}; background: {c.active}; }}
    QMenu::separator {{ height: 1px; margin: 4px; background: {c.border}; }}
    QStatusBar {{ color: {c.muted}; border-top: 1px solid {c.border}; padding: {y}px; }}
    QStatusBar::item {{ border: 0; }}
    QLabel#formHint, QLabel#metricCaption, QLabel#logHint {{ color: {c.muted}; }}
    QLabel#formWarning {{ color: {c.warning}; }}
    QFrame#metricTile {{ background: {c.surface}; border: 1px solid {c.border}; border-radius: 7px; }}
    QLabel#metricValue[problem="true"] {{ color: {c.error}; }}
    QLabel#logCount {{
        background: {c.active}; color: {c.focus}; font-weight: 600;
        padding: {y}px {x}px; border-radius: 5px;
    }}
    QPushButton#logPrimary {{
        background: {ACCENT}; color: {ON_ACCENT}; font-weight: 600; border-color: {ACCENT};
    }}
    QPushButton#logPrimary:hover {{ background: #f39432; }}
    QPushButton#logPrimary:pressed {{ background: #d97010; }}
    QPushButton#logPrimary:focus {{ border-color: {c.text}; }}
    QPushButton#logPrimary:disabled {{ background: {c.window}; color: {c.muted}; border-color: {c.border}; }}
    """
