# Design notes

## Scope relative to existing tools

Verilator already parses and checks SystemVerilog, translates designs into executable C++ models, and supports waveform tracing. Linde relies on that backend rather than introducing another simulator. The project code supplies the embedded C driver interface, a separate reference implementation, contract checks, deterministic transactions, and the comparison loop.

cocotb provides a broader Python coroutine based testbench environment and simulator integration. Linde's current distinction is the execution of the same C17 driver callbacks against both a hand-written C++ model and compiled RTL. This is a narrower workflow, not a replacement for cocotb.

SystemRDL, PeakRDL, OpenTitan reggen, and RgGen already cover register description and generation use cases. Linde version 1 intentionally supports a small YAML schema for the bundled timer and FIFO. It does not claim to implement SystemRDL or replace those register generators. A SystemRDL importer is a possible future extension only if it can feed the driver-versus-RTL differential flow without duplicating existing generation tools.

The present MMIO bus has one synchronous request and a fixed one-cycle completion. APB support is future work; any addition must implement and test setup, access, wait, and response behavior against the Arm specification.

## Name search note

Before creating this repository, searches for the exact hardware/software toolkit name did not surface a directly matching GitHub project. `Linde` is also the established name and trademark of a global industrial gases and engineering company. This is a relevant naming collision, not evidence that the project has exclusive rights to the name or that legal clearance has been completed. The company describes its business on its [official site](https://www.linde.com/about-us).
