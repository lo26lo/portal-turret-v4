"""Run one Linux process per sample, with three fictional memory series and no device."""

from __future__ import annotations

import gc
import json
import os
import sys
import time

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtWidgets import QApplication
from tools.turret_app.widgets import TimeSeries


def main() -> None:
    if not sys.platform.startswith("linux"):
        raise SystemExit("Run this peak-RSS benchmark on Linux.")
    import resource

    def peak_mib() -> float:
        return round(resource.getrusage(resource.RUSAGE_SELF).ru_maxrss / 1024, 2)

    names = ("Cache", "Documents", "Images")
    size = 100_000
    qt = QApplication.instance() or QApplication([])
    plot = TimeSeries("Mémoire", "Mio", names, ["#287A62", "#A14534", "#4C59AC"])
    plot.setFixedSize(860, 360)
    plot.show()
    qt.processEvents()
    try:
        rows = [
            (float(i), {name: float(20 * j + (i // 150) % 11) for j, name in enumerate(names)})
            for i in range(size)
        ]
        gc.collect()
        baseline = peak_mib()
        start = time.perf_counter()
        plot.replay(rows, names)
        qt.processEvents()
        image = plot.grab()
        elapsed = time.perf_counter() - start
        rendered = peak_mib()
        if image.isNull():
            raise AssertionError("No image rendered")
        for name in names:
            x, y = plot.curves[name].getData()
            if len(x) != size or len(y) != size:
                raise AssertionError("Incomplete series")
            for i, (timestamp, values) in enumerate(rows):
                if x[i] != timestamp - rows[-1][0] or y[i] != values[name]:
                    raise AssertionError(f"Unexpected data point at {name} {i}")
        print(
            json.dumps(
                dict(
                    series=len(names),
                    points=size,
                    rows_mib=baseline,
                    rendered_mib=rendered,
                    elapsed_ms=round(elapsed * 1000, 1),
                )
            )
        )
    finally:
        plot.close()


if __name__ == "__main__":
    main()
