#!/usr/bin/env python3
"""Measure end-to-end differential comparison throughput for Linde."""

from __future__ import annotations

import argparse
import json
import platform
import shutil
import statistics
import subprocess
import tempfile
import time
from pathlib import Path


def version(command: list[str]) -> str | None:
    executable = shutil.which(command[0])
    if executable is None:
        return None
    result = subprocess.run([executable, *command[1:]], text=True, capture_output=True, check=False)
    return (result.stdout or result.stderr).splitlines()[0] if result.returncode == 0 else None


def run_sample(binary: Path, device: str, seed: int, cases: int, trace: bool) -> tuple[float, int, str]:
    trace_path: Path | None = None
    with tempfile.TemporaryDirectory(prefix="linde-bench-") as temporary:
        if trace:
            trace_path = Path(temporary) / f"{device}.vcd"
        command = [str(binary), "compare", "--device", device, "--seed", str(seed), "--cases", str(cases)]
        if trace_path is not None:
            command.extend(["--trace", str(trace_path)])
        start = time.perf_counter()
        result = subprocess.run(command, text=True, capture_output=True, check=False)
        elapsed = time.perf_counter() - start
        if result.returncode != 0:
            details = "\n".join(part for part in (result.stdout.strip(), result.stderr.strip()) if part)
            raise RuntimeError(f"benchmark command failed ({result.returncode}): {details}")
        if trace_path is not None and not trace_path.is_file():
            raise RuntimeError("trace-enabled run did not produce a VCD file")
        return elapsed, trace_path.stat().st_size if trace_path is not None else 0, result.stdout.strip()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=Path("build/release/linde"))
    parser.add_argument("--cases", type=int, default=100_000)
    parser.add_argument("--repeats", type=int, default=5)
    parser.add_argument("--seed", type=int, default=20261127)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    binary = args.binary.resolve()
    if not binary.is_file():
        parser.error(f"binary does not exist: {binary}")
    if not 1 <= args.cases <= 100_000:
        parser.error("--cases must be in [1, 100000] (the trace size limit)")
    if not 1 <= args.repeats <= 20:
        parser.error("--repeats must be in [1, 20]")
    if not 0 <= args.seed <= 0xFFFFFFFF:
        parser.error("--seed must fit in uint32")

    measurements = []
    for device in ("timer", "fifo"):
        for tracing in (False, True):
            durations, trace_sizes = [], []
            for _ in range(args.repeats):
                elapsed, trace_size, _ = run_sample(binary, device, args.seed, args.cases, tracing)
                durations.append(elapsed)
                if tracing:
                    trace_sizes.append(trace_size)
            median = statistics.median(durations)
            measurements.append({
                "device": device,
                "trace_enabled": tracing,
                "cases_per_run": args.cases,
                "repeats": args.repeats,
                "seed": args.seed,
                "wall_seconds_each_run": durations,
                "median_wall_seconds": median,
                "operations_per_second": args.cases / median,
                "vcd_bytes_each_run": trace_sizes,
            })

    report = {
        "measurement": "end-to-end CLI differential comparison; process startup is included",
        "host": {
            "platform": platform.platform(),
            "architecture": platform.machine(),
            "python": platform.python_version(),
            "compiler": version(["g++", "--version"]),
            "cmake": version(["cmake", "--version"]),
            "verilator": version(["verilator", "--version"]),
        },
        "binary": binary.name,
        "build_type": "Release",
        "method": "Each sample starts a fresh linde process. The report uses median wall time; VCD-enabled and VCD-disabled runs are measured separately. No cross-project performance claim is made.",
        "results": measurements,
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"wrote benchmark results to {args.output}")
    for item in measurements:
        trace_label = "with VCD" if item["trace_enabled"] else "without VCD"
        print(f"{item['device']} {trace_label}: {item['operations_per_second']:.0f} operations/s median")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
