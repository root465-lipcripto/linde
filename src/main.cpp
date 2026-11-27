#include "linde/contract.hpp"
#include "linde/fifo_sim.hpp"
#include "linde/scenario.hpp"
#include "linde/timer_sim.hpp"
#include "linde_fifo.h"
#include "linde_timer.h"
#include "verilated.h"
#include <charconv>
#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#ifndef LINDE_VERSION
#define LINDE_VERSION "unknown"
#endif

namespace {
std::uint64_t parse_number(std::string_view value, const char *name) {
    std::uint64_t result = 0;
    int base = 10;
    if (value.size() > 2 && value[0] == '0' && (value[1] == 'x' || value[1] == 'X')) { value.remove_prefix(2); base = 16; }
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result, base);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) throw std::runtime_error(std::string("invalid ") + name);
    return result;
}
std::uint32_t parse_u32(std::string_view value, const char *name) {
    const auto parsed = parse_number(value, name);
    if (parsed > UINT32_MAX) throw std::runtime_error(std::string(name) + " exceeds 32 bits");
    return static_cast<std::uint32_t>(parsed);
}
void usage() {
    std::cout << "Usage:\n  linde --help | --version\n  linde contract check <file.yaml>\n  linde contract generate <file.yaml> --out-dir <directory>\n  linde run --device timer --scenario <file.yaml>\n  linde compare --device timer|fifo [--seed N] [--cases N] [--trace file.vcd]\n  linde reduce --device timer --scenario <failing.yaml> --out <reduced.yaml> [--budget N]\n";
}
std::uint32_t next_random(std::uint32_t &state) {
    state ^= state << 13U; state ^= state >> 17U; state ^= state << 5U;
    return state;
}
int compare_timer(std::uint32_t seed, std::uint32_t cases, const std::optional<std::string> &trace) {
    linde::TimerPair reference;
    if (trace) reference.rtl.enable_trace(*trace);
    const struct linde_bus model_bus{&reference.model, linde::model_read, linde::model_write};
    const struct linde_bus rtl_bus{&reference.rtl, linde::rtl_read, linde::rtl_write};
    std::uint32_t random = seed == 0U ? 0x6d2b79f5U : seed;
    for (std::uint32_t i = 0; i < cases; ++i) {
        const auto op = next_random(random) % 8U;
        int lhs = 0, rhs = 0;
        std::uint32_t lv = 0, rv = 0;
        switch (op) {
            case 0: {
                const auto value = next_random(random);
                lhs = model_bus.write32(model_bus.context, 0x14U, value);
                rhs = rtl_bus.write32(rtl_bus.context, 0x14U, value); break;
            }
            case 1: {
                const auto value = next_random(random) % 32U;
                lhs = linde_timer_set_compare(&model_bus, value); rhs = linde_timer_set_compare(&rtl_bus, value); break;
            }
            case 2: lhs = linde_timer_start(&model_bus); rhs = linde_timer_start(&rtl_bus); break;
            case 3: lhs = linde_timer_stop(&model_bus); rhs = linde_timer_stop(&rtl_bus); break;
            case 4: lhs = linde_timer_read_counter(&model_bus, &lv); rhs = linde_timer_read_counter(&rtl_bus, &rv); break;
            case 5: lhs = linde_timer_ack_irq(&model_bus); rhs = linde_timer_ack_irq(&rtl_bus); break;
            case 6: {
                const auto address = static_cast<std::uint32_t>((next_random(random) % 8U) * 4U);
                const auto value = next_random(random);
                lhs = model_bus.write32(model_bus.context, address, value);
                rhs = rtl_bus.write32(rtl_bus.context, address, value); break;
            }
            default: {
                const auto address = static_cast<std::uint32_t>((next_random(random) % 10U) * 4U);
                lhs = model_bus.read32(model_bus.context, address, &lv);
                rhs = rtl_bus.read32(rtl_bus.context, address, &rv); break;
            }
        }
        if (lhs != rhs || ((op == 4U || op == 7U) && lhs == LINDE_OK && lv != rv)) {
            std::cerr << "mismatch: case=" << i << " seed=" << seed << " operation=" << op
                      << " status=" << lhs << "/" << rhs << " value=0x" << std::hex << lv << "/0x" << rv << std::dec << '\n';
            return 1;
        }
        if (reference.model.irq() != reference.rtl.irq()) {
            std::cerr << "mismatch: case=" << i << " seed=" << seed << " irq="
                      << reference.model.irq() << "/" << reference.rtl.irq() << '\n';
            return 1;
        }
        lhs = model_bus.read32(model_bus.context, LINDE_TIMER_COUNTER, &lv);
        rhs = rtl_bus.read32(rtl_bus.context, LINDE_TIMER_COUNTER, &rv);
        if (lhs != rhs || (lhs == LINDE_OK && lv != rv)) {
            std::cerr << "mismatch: case=" << i << " seed=" << seed << " counter=0x"
                      << std::hex << lv << "/0x" << rv << std::dec << '\n';
            return 1;
        }
        if (reference.model.irq() != reference.rtl.irq()) {
            std::cerr << "mismatch: case=" << i << " seed=" << seed << " irq-after-observation="
                      << reference.model.irq() << "/" << reference.rtl.irq() << '\n';
            return 1;
        }
    }
    std::cout << "matched " << cases << " timer operations (seed " << seed << ")\n";
    return 0;
}
int compare_fifo(std::uint32_t seed, std::uint32_t cases, const std::optional<std::string> &trace) {
    linde::FifoPair pair;
    if (trace) pair.rtl.enable_trace(*trace);
    const struct linde_bus model_bus{&pair.model, linde::fifo_model_read, linde::fifo_model_write};
    const struct linde_bus rtl_bus{&pair.rtl, linde::fifo_rtl_read, linde::fifo_rtl_write};
    std::uint32_t random = seed == 0U ? 0x6d2b79f5U : seed;
    for (std::uint32_t i = 0; i < cases; ++i) {
        const auto op = next_random(random) % 10U;
        int lhs = 0, rhs = 0;
        std::uint32_t lv = 0, rv = 0;
        if (op < 4U || op == 9U) {
            const auto value = next_random(random);
            const auto address = op == 9U ? LINDE_FIFO_STATUS : LINDE_FIFO_DATA;
            lhs = model_bus.write32(model_bus.context, address, value);
            rhs = rtl_bus.write32(rtl_bus.context, address, value);
        } else if (op < 8U) {
            lhs = linde_fifo_read(&model_bus, &lv);
            rhs = linde_fifo_read(&rtl_bus, &rv);
            if (lhs == LINDE_OK && lv != rv) {
                std::cerr << "mismatch: device=fifo case=" << i << " seed=" << seed << " data=0x"
                          << std::hex << lv << "/0x" << rv << std::dec << '\n';
                return 1;
            }
        } else {
            lhs = model_bus.read32(model_bus.context, LINDE_FIFO_STATUS, &lv);
            rhs = rtl_bus.read32(rtl_bus.context, LINDE_FIFO_STATUS, &rv);
        }
        if (lhs != rhs || ((op == 8U || op == 9U) && lhs == LINDE_OK && lv != rv)) {
            std::cerr << "mismatch: device=fifo case=" << i << " seed=" << seed << " operation=" << op
                      << " status=" << lhs << "/" << rhs << '\n';
            return 1;
        }
        lhs = model_bus.read32(model_bus.context, LINDE_FIFO_STATUS, &lv);
        rhs = rtl_bus.read32(rtl_bus.context, LINDE_FIFO_STATUS, &rv);
        if (lhs != rhs || (lhs == LINDE_OK && lv != rv)) {
            std::cerr << "mismatch: device=fifo case=" << i << " seed=" << seed << " operation=" << op << " fifo_status=0x"
                      << std::hex << lv << "/0x" << rv << std::dec << '\n';
            return 1;
        }
    }
    std::cout << "matched " << cases << " FIFO operations (seed " << seed << ")\n";
    return 0;
}
}

int main(int argc, char **argv) {
    Verilated::traceEverOn(true);
    try {
        if (argc == 1 || std::string_view(argv[1]) == "--help" || std::string_view(argv[1]) == "-h") { usage(); return 0; }
        if (std::string_view(argv[1]) == "--version") { std::cout << "linde " << LINDE_VERSION << '\n'; return 0; }
        if (std::string_view(argv[1]) == "contract" && argc == 4 && std::string_view(argv[2]) == "check") {
            const auto contract = linde::load_contract(argv[3]);
            std::cout << contract.device << ": " << contract.registers.size() << " registers; contract v" << contract.version << " valid\n";
            return 0;
        }
        if (std::string_view(argv[1]) == "contract" && argc == 6 && std::string_view(argv[2]) == "generate" && std::string_view(argv[4]) == "--out-dir") {
            const auto contract = linde::load_contract(argv[3]);
            linde::generate_contract(contract, argv[5]);
            std::cout << "generated C, SystemVerilog, Markdown, and JSON views for " << contract.device << '\n';
            return 0;
        }
        if (std::string_view(argv[1]) == "run" && argc == 5 && std::string_view(argv[2]) == "--device" &&
            std::string_view(argv[3]) == "timer" && std::string_view(argv[4]) == "--scenario")
            throw std::runtime_error("missing scenario path");
        if (std::string_view(argv[1]) == "run" && argc == 6 && std::string_view(argv[2]) == "--device" &&
            std::string_view(argv[3]) == "timer" && std::string_view(argv[4]) == "--scenario")
            return linde::run_timer_scenario(linde::load_scenario(argv[5]));
        if (std::string_view(argv[1]) == "reduce") {
            std::string device, input, output;
            std::size_t budget = 500U;
            for (int i = 2; i < argc; ++i) {
                const std::string_view arg(argv[i]);
                if (i + 1 >= argc) throw std::runtime_error("missing value after " + std::string(arg));
                const auto value = std::string_view(argv[++i]);
                if (arg == "--device") device = value;
                else if (arg == "--scenario") input = value;
                else if (arg == "--out") output = value;
                else if (arg == "--budget") budget = static_cast<std::size_t>(parse_u32(value, "reduction budget"));
                else throw std::runtime_error("unknown option: " + std::string(arg));
            }
            if (device != "timer" || input.empty() || output.empty()) throw std::runtime_error("reduce requires --device timer, --scenario, and --out");
            const auto scenario = linde::load_scenario(input);
            const auto result = linde::reduce_scenario(scenario, [](const linde::Scenario &candidate) -> std::optional<std::string> {
                const auto outcome = linde::evaluate_timer_scenario(candidate);
                if (outcome.differential) return outcome.signature;
                return std::nullopt;
            }, budget);
            linde::write_scenario(result.reduced, output);
            std::cout << "reduced " << scenario.steps.size() << " to " << result.reduced.steps.size() << " steps after "
                      << result.attempts << " attempts; signature=" << result.signature << '\n';
            return 0;
        }
        if (std::string_view(argv[1]) == "compare") {
            std::string device;
            std::uint32_t seed = 1U, cases = 1000U;
            std::optional<std::string> trace;
            for (int i = 2; i < argc; ++i) {
                const std::string_view arg(argv[i]);
                if (i + 1 >= argc) throw std::runtime_error("missing value after " + std::string(arg));
                const auto value = std::string_view(argv[++i]);
                if (arg == "--device") device = value;
                else if (arg == "--seed") seed = parse_u32(value, "seed");
                else if (arg == "--cases") cases = parse_u32(value, "case count");
                else if (arg == "--trace") trace = std::string(value);
                else throw std::runtime_error("unknown option: " + std::string(arg));
            }
            if (device != "timer" && device != "fifo") throw std::runtime_error("supported devices: timer, fifo");
            if (cases == 0U || cases > 1000000U) throw std::runtime_error("cases must be in [1, 1000000]");
            if (trace && cases > 100000U) throw std::runtime_error("VCD is limited to 100000 cases");
            return device == "timer" ? compare_timer(seed, cases, trace) : compare_fifo(seed, cases, trace);
        }
        usage();
        return 2;
    } catch (const std::exception &e) {
        std::cerr << "linde: " << e.what() << '\n';
        return 2;
    }
}
