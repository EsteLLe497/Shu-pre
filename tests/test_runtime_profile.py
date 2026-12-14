"""Validate one completed SHUPRE_RUNTIME_BENCHMARK run, including missing GPU data."""

import csv
from math import isclose, isfinite
from pathlib import Path
import sys


def check_capture(path, scene, size, timestamps):
    with path.open(encoding="utf-8", newline="") as source:
        rows = list(csv.DictReader(source))
    if len(rows) != 240:
        raise ValueError(f"{path}: expected 240 frames, got {len(rows)}")

    valid = 0
    for index, row in enumerate(rows):
        frame = int(row["frame"])
        if frame != int(rows[0]["frame"]) + index or row["scene"] != scene:
            raise ValueError(f"{path}: unexpected frame or scene at {frame}")
        if (row["width"], row["height"]) != size:
            raise ValueError(f"{path}: inconsistent render size")
        times = {k: float(v) for k, v in row.items() if k.endswith("_ms") and v}
        if any(not isfinite(t) or t < 0 for t in times.values()):
            raise ValueError(f"{path}: invalid duration at {frame}")
        if times["interval_ms"] <= 0 or int(row["vertices"]) <= 0:
            raise ValueError(f"{path}: missing frame or character at {frame}")

        if row["gpu_ms"]:
            valid += 1
        for suffix, total in (("_cpu_ms", "draw_ms"), ("_gpu_ms", "gpu_ms")):
            passes = [v for k, v in row.items() if k.endswith(suffix)]
            if not row[total] and total == "gpu_ms" and not any(passes):
                continue
            if not passes or not all(passes) or not isclose(
                sum(map(float, passes)), times[total], abs_tol=0.001, rel_tol=1e-5
            ):
                raise ValueError(f"{path}: {total} mismatch at {frame}")
    if timestamps != (valid > 0):
        raise ValueError(f"{path}: unexpected number of GPU samples ({valid})")
    print(f"{path.name}: {len(rows)} frames, {valid} GPU samples")


def check_run(folder):
    with (folder / "fields.csv").open(encoding="utf-8", newline="") as source:
        first = next(csv.DictReader(source))
    size = first["width"], first["height"]
    titles = ("fields", "coast", "tunnel")
    games = ("game", "no-plants", "no-water", "no-batch", "no-queries", "recheck")
    for name in titles + games:
        check_capture(folder / f"{name}.csv", name if name in titles else "game",
                      size, name != "no-queries")


if __name__ == "__main__":
    check_run(Path(sys.argv[1] if len(sys.argv) > 1 else ".runtime-local"))
