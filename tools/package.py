#!/usr/bin/env python3
"""Create a relocatable Linux x86-64 source-and-binary archive."""

from __future__ import annotations

import argparse
import ctypes.util
import hashlib
import re
import shutil
import stat
import subprocess
import tarfile
import tempfile
from pathlib import Path


def copy_tree(source_root: Path, stage: Path, items: tuple[str, ...]) -> None:
    for item in items:
        source = source_root / item
        target = stage / "share" / "linde" / item
        if source.is_dir():
            shutil.copytree(source, target)
        else:
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, target)


def locate_yaml_library() -> Path | None:
    candidates = []
    if shutil.which("ldconfig"):
        result = subprocess.run(["ldconfig", "-p"], text=True, capture_output=True, check=False)
        for line in result.stdout.splitlines():
            if "libyaml-cpp.so.0.8 " in line:
                match = re.search(r"=>\s+(\S+)$", line)
                if match:
                    candidates.append(Path(match.group(1)))
    found = ctypes.util.find_library("yaml-cpp")
    if found and "/" in found:
        candidates.append(Path(found))
    candidates.extend(Path(folder) / "libyaml-cpp.so.0.8" for folder in (
        "/usr/lib64", "/usr/lib/x86_64-linux-gnu", "/lib64", "/lib/x86_64-linux-gnu"))
    return next((candidate.resolve() for candidate in candidates if candidate.is_file()), None)


def locate_yaml_license() -> Path | None:
    candidates = (
        Path("/usr/share/licenses/yaml-cpp/LICENSE"),
        Path("/usr/share/doc/libyaml-cpp-dev/copyright"),
    )
    return next((candidate for candidate in candidates if candidate.is_file()), None)


def required_symbol_version(binary: Path, namespace: str) -> str:
    result = subprocess.run(["readelf", "--version-info", str(binary)], text=True, capture_output=True, check=False)
    if result.returncode != 0:
        raise RuntimeError(f"readelf could not inspect {binary}: {result.stderr.strip()}")
    versions = re.findall(rf"{re.escape(namespace)}([0-9]+(?:\.[0-9]+)+)", result.stdout)
    if not versions:
        raise RuntimeError(f"could not find a {namespace} requirement in {binary}")
    version = max(set(versions), key=lambda value: tuple(int(part) for part in value.split(".")))
    return namespace + version


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--binary", type=Path, default=Path("build/release-clean/linde"))
    parser.add_argument("--mutation-binary", type=Path, default=Path("build/release-clean/linde_mutation_check"))
    parser.add_argument("--yaml-library", type=Path)
    parser.add_argument("--yaml-license", type=Path)
    parser.add_argument("--output-dir", type=Path, default=Path("build/package"))
    args = parser.parse_args()
    source = args.source.resolve()
    binary = args.binary.resolve()
    mutation_binary = args.mutation_binary.resolve()
    yaml_library = args.yaml_library.resolve() if args.yaml_library else locate_yaml_library()
    yaml_license = args.yaml_license.resolve() if args.yaml_license else locate_yaml_license()
    output_dir = args.output_dir.resolve()
    output = output_dir / "linde-0.1.0-linux-x86_64.tar.gz"
    sums = output_dir / "SHA256SUMS"
    if yaml_library is None:
        parser.error("could not locate libyaml-cpp.so.0.8; pass --yaml-library")
    if yaml_license is None:
        parser.error("could not locate the yaml-cpp license; pass --yaml-license")
    for path in (binary, mutation_binary, yaml_library, yaml_license, source / "README.md", source / "LICENSE"):
        if not path.is_file():
            parser.error(f"required input does not exist: {path}")
    if output.exists() or sums.exists():
        parser.error(f"refusing to overwrite package output in {output_dir}")

    output_dir.mkdir(parents=True, exist_ok=True)
    glibc_version = required_symbol_version(binary, "GLIBC_")
    glibcxx_version = required_symbol_version(binary, "GLIBCXX_")
    cxxabi_version = required_symbol_version(binary, "CXXABI_")
    with tempfile.TemporaryDirectory(prefix="linde-package-") as temporary:
        stage = Path(temporary) / "linde-0.1.0"
        (stage / "bin").mkdir(parents=True)
        (stage / "libexec").mkdir()
        (stage / "lib").mkdir()
        (stage / "share" / "licenses" / "yaml-cpp").mkdir(parents=True)
        (stage / "include" / "linde").mkdir(parents=True)
        (stage / "bin" / "linde").write_text(
            '#!/bin/sh\n'
            'root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd) || exit 1\n'
            'LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"\n'
            'export LD_LIBRARY_PATH\n'
            'exec "$root/libexec/linde" "$@"\n', encoding="utf-8")
        (stage / "bin" / "linde_mutation_check").write_text(
            '#!/bin/sh\n'
            'root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd) || exit 1\n'
            'LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"\n'
            'export LD_LIBRARY_PATH\n'
            'exec "$root/libexec/linde_mutation_check" "$@"\n', encoding="utf-8")
        for launcher in (stage / "bin" / "linde", stage / "bin" / "linde_mutation_check"):
            launcher.chmod(launcher.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
        shutil.copy2(binary, stage / "libexec" / "linde")
        shutil.copy2(mutation_binary, stage / "libexec" / "linde_mutation_check")
        shutil.copy2(yaml_library, stage / "lib" / "libyaml-cpp.so.0.8")
        shutil.copy2(yaml_license, stage / "share" / "licenses" / "yaml-cpp" / "LICENSE")
        for folder, files in (
            ("drivers/include/linde", ["fifo_regs.h", "timer_regs.h"]),
            ("drivers/include", ["linde_bus.h", "linde_fifo.h", "linde_timer.h"]),
        ):
            destination = stage / "include" / "linde"
            for name in files:
                shutil.copy2(source / folder / name, destination / name)
        copy_tree(source, stage, ("contracts", "examples", "rtl", "docs", "README.md", "LICENSE", "CHANGELOG.md"))
        (stage / "README-PACKAGE.txt").write_text(
            "Linde 0.1.0 Linux x86-64 package\n\n"
            "Run bin/linde --help. The production CLI executable is in libexec/linde; "
            "bin/linde supplies the bundled yaml-cpp library path. The package also "
            "contains linde_mutation_check as a test fixture demonstration, not as a "
            "supported end-user subcommand.\n\n"
            f"Runtime requirements: x86-64 Linux, {glibc_version} or newer, host "
            f"libstdc++ providing {glibcxx_version} and {cxxabi_version}, and "
            "libatomic. "
            "yaml-cpp 0.8 is bundled. No Verilator is needed "
            "to run the precompiled timer and FIFO models.\n\n"
            "The Verilator RTL sources, contracts, examples, headers, and documentation "
            "are included for inspection. Adding a peripheral requires rebuilding Linde.\n",
            encoding="utf-8")
        with tarfile.open(output, "w:gz", format=tarfile.PAX_FORMAT) as archive:
            archive.add(stage, arcname=stage.name)
    digest = hashlib.sha256(output.read_bytes()).hexdigest()
    sums.write_text(f"{digest}  {output.name}\n", encoding="ascii")
    print(f"created {output}")
    print(f"sha256 {digest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
