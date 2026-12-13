"""Profile the standalone Qt log view on generated text, without I/O or a worker."""

import os
import statistics
import time

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtWidgets import QApplication
from tools.turret_app.log_tab import LogPanel
from tools.turret_app.reports import MAX_LINES, display_lines


def measure(rebuild: bool) -> None:
    qt = QApplication.instance() or QApplication([])
    panel = LogPanel()
    panel.setFixedSize(860, 360)
    panel.show()
    qt.processEvents()
    samples = []
    try:
        for batch in range(200):
            text = "\n".join(f"Info — Document {batch * 50 + n} chargé" for n in range(50))
            start = time.perf_counter()
            if rebuild:
                panel.entries.extend(display_lines(text))
                panel.entries = panel.entries[-MAX_LINES:]
                panel.render()
            else:
                panel.append(text)
            qt.processEvents()
            samples.append((time.perf_counter() - start) * 1000)
        retained = panel.view.document().blockCount()
        if retained != MAX_LINES or not panel.view.toPlainText().endswith("9999 chargé"):
            raise AssertionError("Unexpected contents of the log view")
        print(f"200 batches of 50 lines, {retained} lines retained")
        print(f"Median {statistics.median(samples):.2f} ms per batch")
        print(f"p95 {statistics.quantiles(samples, n=100, method='inclusive')[94]:.2f} ms per batch")
    finally:
        panel.close()


if __name__ == "__main__":
    for trial in range(1, 4):
        print(f"Trial {trial} — full redraw")
        measure(True)
        print(f"Trial {trial} — incremental")
        measure(False)
