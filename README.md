# Linde

Linde is a hardware/software contract testing toolkit for checking embedded C drivers against SystemVerilog peripherals and separately written C++ reference models. Its first implementation focuses on small memory-mapped devices that can be exercised on a Linux workstation.

The name and tagline describe the boundary the tool tests: **Where software meets silicon.** Linde uses Verilator to compile RTL into an executable model; it does not implement its own HDL simulator.

## Current implementation

- Versioned YAML contracts (format version 1) with register offsets, reset values, access modes, and bit fields.
- Contract validation for duplicate names and offsets, unsupported access modes, invalid widths, reset overflow, unaligned addresses, overlapping fields, and out-of-range addresses.
- Deterministic generation of C register constants, SystemVerilog offset and mask constants, Markdown register tables, and JSON inspection files.
- A synthesizable 32-bit timer peripheral and a parameterized synchronous FIFO peripheral in SystemVerilog.
- C17 timer and FIFO drivers that use the same callback based MMIO interface for the reference and RTL backends.
- Independently implemented C++ reference models for the timer and FIFO.
- Seeded differential operation generation with result, status, counter, IRQ, FIFO occupancy, and data-order comparisons.
- Timer scenarios with reset, reads, writes, cycle advances, driver calls, and IRQ expectations.
- Group deletion reduction for timer scenarios, retaining the original mismatch signature and refusing to overwrite output files.
- VCD output for timer and FIFO comparisons and a controlled one-cycle-early timer mutation used to demonstrate detection.

The CLI currently supports `--help`, `--version`, `contract check`, `contract generate`, `run` for timer scenarios, `compare` for the timer and FIFO, and `reduce` for reproducible timer-scenario failures. The examples below use only commands implemented in this tree.

## Build requirements

- Linux x86-64
- CMake 3.25 or newer
- GCC or Clang with C17 and C++20 support
- Ninja
- Verilator 5.x
- yaml-cpp 0.8

The project builds without administrator privileges when these tools and the yaml-cpp development files are available. No physical device, FPGA, or USB programmer is used.

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

For an optimized build:

```sh
cmake --preset release
cmake --build --preset release
ctest --preset release
```

## Validate and generate a contract

```sh
build/debug/linde contract check contracts/timer.yaml
build/debug/linde contract generate contracts/timer.yaml --out-dir build/generated/timer
```

Generation refuses to overwrite any of its output files. The contract language is intentionally smaller than SystemRDL: it describes a single 8-, 16-, or 32-bit register bank with `rw`, `ro`, `wo`, and `w1c` register access modes and non-overlapping named fields. Reserved bits are the portions of a register that have no declared field. YAML is parsed as data; it is never used to run commands.

## Run a timer scenario

```sh
build/debug/linde run --device timer --scenario examples/timer.yaml
```

The scenario is validated in full before it executes. It has limits of 1 MiB, 100,000 steps, 32 levels of nesting, 50,000 YAML nodes, and 1,000,000 simulated cycles. Supported steps are reset, register read/write, bounded cycle advance, timer-driver operations, and IRQ expectations. Scenario files cannot invoke shell commands or name external input files.

## Compare driver behavior

The driver is compiled once and called through two MMIO callback tables. One table reaches a hand-written reference model; the other reaches the SystemVerilog model compiled by Verilator.

```sh
build/debug/linde compare --device timer --seed 42 --cases 10000
build/debug/linde compare --device fifo --seed 77 --cases 10000
```

The random stream is deterministic for a given seed. Timer cases include invalid register writes and unmapped accesses. FIFO cases exercise enqueue, dequeue, empty reads, overflow writes, status, occupancy, and ordering. The current comparator reports the case and differing values; it does not persist a full transaction report.

For an existing failing timer scenario, the reducer deletes operation groups and keeps reductions that reproduce the same result or IRQ mismatch signature. It has a bounded attempt budget and does not claim to find a globally minimal case.

```sh
build/debug/linde reduce --device timer --scenario build/failing-timer.yaml \
  --out build/failing-timer-minimal.yaml --budget 500
build/debug/linde run --device timer --scenario build/failing-timer-minimal.yaml
```

Timer and FIFO runs can emit an RTL-derived VCD file. Existing files are not overwritten, and tracing is limited to 100,000 cases.

```sh
build/debug/linde compare --device timer --seed 42 --cases 100 --trace build/timer.vcd
build/debug/linde compare --device fifo --seed 42 --cases 100 --trace build/fifo.vcd
```

Open a VCD file with [GTKWave](https://gtkwave.sourceforge.net/) to inspect the captured clock, reset, request, address, data, response, and interrupt signals.

## Benchmarks

`tools/benchmark.py` measures end-to-end CLI comparison throughput, including process startup. It measures VCD-enabled and VCD-disabled runs separately and writes the raw samples and host tool versions as JSON. To repeat the measurement against a Release build:

```sh
python3 tools/benchmark.py --binary build/release/linde \
  --cases 100000 --repeats 5 --seed 20261127 \
  --output build/benchmark-results.json
```

The checked-in [`benchmark results`](benchmarks/results-2026-11-27.json) were measured on Fedora 45 x86-64 with GCC 16.2.1, CMake 4.3.0, and Verilator 5.046. Median rates were 4.93 million timer operations/s and 4.83 million FIFO operations/s without tracing, and 1.19 million timer operations/s and 1.21 million FIFO operations/s with VCD enabled. Each sample runs 100,000 operations and results are medians of five fresh processes. These figures describe this host and build only; they are not comparisons against other tools.

## Binary package

`tools/package.py` assembles the Linux x86-64 Release binary, its precompiled timer and FIFO models, required YAML runtime library, contracts, examples, RTL sources, headers, license, and documentation. The package includes `linde_mutation_check` as a test-fixture demonstration. It does not require Verilator at runtime; rebuilding after adding a peripheral does require Verilator and the development dependencies.

The package requires x86-64 Linux with glibc 2.38 or newer, a host `libstdc++` providing `GLIBCXX_3.4.32` and `CXXABI_1.3.15`, and `libatomic`. The `bin/linde` launcher loads the bundled yaml-cpp 0.8 library. `tools/package.py` writes `linde-0.1.0-linux-x86_64.tar.gz` and a matching `SHA256SUMS`, refuses to overwrite them, and accepts the YAML library path explicitly. This is a locally built package; no public binary release is available yet.

## Mutation fixture

The test suite includes a timer RTL fixture whose compare interrupt is intentionally one clock early. It remains separate from the production timer RTL.

```sh
build/debug/linde_mutation_check
build/debug/linde_mutation_check --trace build/timer-mutation.vcd
```

The check uses a directed compare value and reports success only when the independent reference and defective RTL disagree on IRQ state.

## Bus and timing model

The initial bus is a synchronous, single-request MMIO interface with a one-cycle completion and an error response for unmapped, unaligned, or disallowed accesses. It is not AMBA APB. A bus callback represents one bounded transaction. Timer register reads return the value present before that transaction's rising edge; the edge then advances the timer. The timer compares the pre-increment counter against the compare register and holds its interrupt until a write-one-to-clear acknowledgment. Counter overflow wraps modulo 2^32.

The FIFO has a default depth of four words. Writes to a full FIFO and reads from an empty FIFO return errors without changing occupancy. Data reads pop one word at the completing edge. Its RTL depth parameter supports values from 1 through 65,535; non-power-of-two depths wrap their pointers at the configured final entry.

## Verification status and limits

The tested host build uses Fedora 45 x86-64, GCC 16.2.1, CMake 4.3.0, Ninja 1.13.2, Verilator 5.046, and yaml-cpp 0.8.0. Debug, clean Release, and AddressSanitizer/UndefinedBehaviorSanitizer builds pass the 14-test CTest suite. Verilator `-Wall` lint passes for the timer, FIFO, and mutation fixture. Ten thousand seeded operations matched for each peripheral. The controlled early-interrupt mutation is detected and its scenario is reduced from four steps to three.

This version has no APB backend, GPIO peripheral, generic scenario engine for FIFO, dedicated replay/report format, transaction JSON trace, FST output, or formal verification flow. The checked-in benchmark measurements are a reproducible baseline, not a broad benchmark study. It has not been synthesized or tested on physical hardware. Verilator uses a compiled, two-state execution model, so X/Z behavior and analog or board-level effects are outside this simulation.

The public source repository is [root465-lipcripto/linde](https://github.com/root465-lipcripto/linde). Tagged binary packages are distributed through the repository's [Releases page](https://github.com/root465-lipcripto/linde/releases); the working-tree package is a separate validation artifact.

## Project references

- [Verilator documentation](https://verilator.org/guide/latest/overview.html) describes compiling Verilog and SystemVerilog into executable C++ or SystemC models.
- [cocotb documentation](https://docs.cocotb.org/en/stable/) describes a Python based coroutine testbench environment for HDL simulators.
- [SystemRDL 2.0](https://www.accellera.org/downloads/standards/systemrdl) and [PeakRDL](https://peakrdl.readthedocs.io/en/latest/) provide a standard register description and generators for broader register collateral.
- [OpenTitan reggen](https://opentitan.org/book/util/reggen/) generates register RTL, headers, and documentation from HJSON descriptions.
- [RgGen](https://github.com/rggen/rggen) generates RTL, software headers, register models, and documentation from register map descriptions.
- [AMBA APB specification](https://support.arm.com/documentation/ihi0024/e/?sc_lang=en) defines a bus protocol that Linde does not yet implement.
