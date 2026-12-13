"""Time and profile only the offline CSV reader, using the historic minimal fixture."""

import gc
import statistics
import tempfile
import time
import tracemalloc
from pathlib import Path

from tools.turret_app.recording import read_recording

HEADER = "time,hallLeft,hallRight,heapKb,imuX,imuY,imuZ,targets,framesPerS\n"
ROW = "1,0,0,32,1,2,3,0,0\n"


def measure(path: Path, count: int) -> None:
    path.write_bytes((HEADER + ROW * count).encode())
    times = []
    for _ in range(5):
        gc.collect()
        start = time.perf_counter()
        rows = read_recording(path)
        times.append(time.perf_counter() - start)
        if len(rows) != count:
            raise AssertionError("Missing rows")
        del rows
    gc.collect()
    tracemalloc.start()
    try:
        rows = read_recording(path)
        _, peak = tracemalloc.get_traced_memory()
        if len(rows) != count:
            raise AssertionError("Missing rows")
    finally:
        tracemalloc.stop()
    print(
        f"{count} rows | {path.stat().st_size} bytes | "
        f"{statistics.median(times) * 1_000:.1f} ms | {peak / 2**20:.2f} MiB Python peak"
    )


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        for size in (1_000, 10_000, 100_000):
            measure(Path(folder) / "synthetic.csv", size)
