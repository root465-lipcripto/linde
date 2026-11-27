#!/usr/bin/env python3
import pathlib
import subprocess
import sys
import tempfile


def main() -> int:
    executable = pathlib.Path(sys.argv[1])
    source = pathlib.Path(sys.argv[2])
    with tempfile.TemporaryDirectory(prefix="linde-contract-") as temporary:
        root = pathlib.Path(temporary)
        for device in ("timer", "fifo"):
            output = root / device
            result = subprocess.run(
                [str(executable), "contract", "generate", str(source / "contracts" / f"{device}.yaml"), "--out-dir", str(output)],
                check=False,
                capture_output=True,
                text=True,
            )
            if result.returncode != 0:
                print(result.stderr, file=sys.stderr, end="")
                return result.returncode
            generated = (output / f"{device}_regs.h").read_bytes()
            checked_in = (source / "drivers" / "include" / "linde" / f"{device}_regs.h").read_bytes()
            if generated != checked_in:
                print(f"generated header differs from checked-in {device} contract view", file=sys.stderr)
                return 1
            generated_sv = (output / f"{device}_regs.svh").read_bytes()
            checked_in_sv = (source / "rtl" / device / f"{device}_regs.svh").read_bytes()
            if generated_sv != checked_in_sv:
                print(f"generated SystemVerilog constants differ from checked-in {device} view", file=sys.stderr)
                return 1
    print("checked-in C register headers match generated contract output")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
