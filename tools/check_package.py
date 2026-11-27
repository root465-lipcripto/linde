#!/usr/bin/env python3
"""Verify a generated archive from a fresh temporary extraction."""

from __future__ import annotations

import argparse
import hashlib
import os
import subprocess
import tarfile
import tempfile
from pathlib import Path


def run(command: list[str], env: dict[str, str]) -> str:
    result = subprocess.run(command, text=True, capture_output=True, env=env, check=False)
    if result.returncode != 0:
        raise RuntimeError(f"command failed ({result.returncode}): {' '.join(command)}\n{result.stderr}")
    return result.stdout.strip()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, required=True)
    parser.add_argument("--checksums", type=Path, required=True)
    args = parser.parse_args()
    archive, checksums = args.archive.resolve(), args.checksums.resolve()
    expected, filename = checksums.read_text(encoding="ascii").split()
    if filename != archive.name or hashlib.sha256(archive.read_bytes()).hexdigest() != expected:
        raise RuntimeError("package checksum does not match SHA256SUMS")
    env = dict(os.environ)
    env.pop("LD_LIBRARY_PATH", None)
    with tempfile.TemporaryDirectory(prefix="linde-extracted-check-") as temporary:
        with tarfile.open(archive, "r:gz") as package:
            package.extractall(temporary, filter="data")
        root = Path(temporary) / "linde-0.1.0"
        cli = root / "bin" / "linde"
        mutation = root / "bin" / "linde_mutation_check"
        if run([str(cli), "--version"], env) != "linde 0.1.0":
            raise RuntimeError("extracted CLI version is incorrect")
        run([str(cli), "contract", "check", str(root / "share/linde/contracts/timer.yaml")], env)
        run([str(cli), "run", "--device", "timer", "--scenario", str(root / "share/linde/examples/timer.yaml")], env)
        trace = Path(temporary) / "mutation.vcd"
        result = run([str(mutation), "--trace", str(trace)], env)
        if "detected timer.compare_one_cycle_early" not in result or not trace.is_file() or trace.stat().st_size == 0:
            raise RuntimeError("extracted mutation demonstration or VCD trace failed")
    print("package checksum, extraction, CLI, contract, scenario, mutation, and VCD checks passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
