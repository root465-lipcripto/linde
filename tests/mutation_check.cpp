#include "linde/timer_model.hpp"
#include "linde/timer_mutant_sim.hpp"
#include "linde/scenario.hpp"
#include "linde_timer.h"
#include "verilated.h"
#include <iostream>
#include <optional>
#include <string>

namespace {
int reference_read(void *context, std::uint32_t address, std::uint32_t *value) {
    if (context == nullptr || value == nullptr) return LINDE_EINVAL;
    return static_cast<linde::TimerModel *>(context)->read(address, *value);
}
int reference_write(void *context, std::uint32_t address, std::uint32_t value) {
    if (context == nullptr) return LINDE_EINVAL;
    return static_cast<linde::TimerModel *>(context)->write(address, value);
}
std::uint32_t register_offset(const std::string &name) {
    if (name == "CONTROL") return LINDE_TIMER_CONTROL;
    if (name == "COUNTER") return LINDE_TIMER_COUNTER;
    if (name == "COMPARE") return LINDE_TIMER_COMPARE;
    return LINDE_TIMER_IRQ;
}
std::optional<std::string> mutant_failure(const linde::Scenario &scenario) {
    linde::TimerModel reference;
    linde::TimerMutantSimulation mutant;
    const struct linde_bus model_bus{&reference, reference_read, reference_write};
    const struct linde_bus mutant_bus{&mutant, linde::mutant_read, linde::mutant_write};
    for (const auto &step : scenario.steps) {
        int a = LINDE_OK, b = LINDE_OK;
        std::uint32_t av = 0, bv = 0;
        if (step.kind == linde::ScenarioStep::Kind::reset) { reference.reset(); mutant.reset(); }
        else if (step.kind == linde::ScenarioStep::Kind::tick) { for (std::uint32_t i = 0; i < step.cycles; ++i) reference.tick(); mutant.tick(step.cycles); }
        else if (step.kind == linde::ScenarioStep::Kind::write) {
            const auto address = register_offset(step.register_name);
            a = model_bus.write32(model_bus.context, address, step.value); b = mutant_bus.write32(mutant_bus.context, address, step.value);
        } else if (step.kind == linde::ScenarioStep::Kind::read) {
            const auto address = register_offset(step.register_name);
            a = model_bus.read32(model_bus.context, address, &av); b = mutant_bus.read32(mutant_bus.context, address, &bv);
        } else if (step.kind == linde::ScenarioStep::Kind::expect_irq) {
            if (reference.irq() != mutant.irq()) return "irq:" + std::to_string(reference.irq()) + ':' + std::to_string(mutant.irq());
            continue;
        } else if (step.driver_name == "start") { a = linde_timer_start(&model_bus); b = linde_timer_start(&mutant_bus); }
        else if (step.driver_name == "stop") { a = linde_timer_stop(&model_bus); b = linde_timer_stop(&mutant_bus); }
        else if (step.driver_name == "set_compare") { a = linde_timer_set_compare(&model_bus, step.value); b = linde_timer_set_compare(&mutant_bus, step.value); }
        else if (step.driver_name == "ack_irq") { a = linde_timer_ack_irq(&model_bus); b = linde_timer_ack_irq(&mutant_bus); }
        else if (step.driver_name == "read_counter") { a = linde_timer_read_counter(&model_bus, &av); b = linde_timer_read_counter(&mutant_bus, &bv); }
        else if (step.driver_name == "irq_pending") {
            int ai = 0, bi = 0;
            a = linde_timer_irq_pending(&model_bus, &ai); b = linde_timer_irq_pending(&mutant_bus, &bi);
            av = static_cast<std::uint32_t>(ai); bv = static_cast<std::uint32_t>(bi);
        }
        if (a != b) return "bus_status";
        if (a == LINDE_OK && av != bv && (step.kind == linde::ScenarioStep::Kind::read || step.driver_name == "read_counter" || step.driver_name == "irq_pending"))
            return "read_value";
        if (reference.irq() != mutant.irq()) return "irq:" + std::to_string(reference.irq()) + ':' + std::to_string(mutant.irq());
    }
    return std::nullopt;
}
}

int main(int argc, char **argv) {
    Verilated::traceEverOn(true);
    try {
        if (argc >= 3 && std::string(argv[1]) == "--reduce") {
            const auto scenario = linde::load_scenario(argv[2]);
            const auto result = linde::reduce_scenario(scenario, mutant_failure, 500U);
            if (argc == 5 && std::string(argv[3]) == "--out") linde::write_scenario(result.reduced, argv[4]);
            else if (argc != 3) { std::cerr << "usage: linde_mutation_check --reduce scenario.yaml [--out reduced.yaml]\n"; return 2; }
            std::cout << "reproduced and reduced " << scenario.steps.size() << " steps to " << result.reduced.steps.size()
                      << " after " << result.attempts << " attempts; signature=" << result.signature << '\n';
            return 0;
        }
        linde::TimerModel reference;
        linde::TimerMutantSimulation mutant;
        if (argc == 3 && std::string(argv[1]) == "--trace") mutant.enable_trace(argv[2]);
        else if (argc != 1) { std::cerr << "usage: linde_mutation_check [--trace file.vcd]\n"; return 2; }
        const struct linde_bus model_bus{&reference, reference_read, reference_write};
        const struct linde_bus mutant_bus{&mutant, linde::mutant_read, linde::mutant_write};
        if (linde_timer_set_compare(&model_bus, 1U) != LINDE_OK || linde_timer_set_compare(&mutant_bus, 1U) != LINDE_OK ||
            linde_timer_start(&model_bus) != LINDE_OK || linde_timer_start(&mutant_bus) != LINDE_OK) {
            std::cerr << "mutation setup failed\n"; return 2;
        }
        std::uint32_t a = 0, b = 0;
        if (linde_timer_read_counter(&model_bus, &a) != LINDE_OK || linde_timer_read_counter(&mutant_bus, &b) != LINDE_OK) {
            std::cerr << "mutation observation failed\n"; return 2;
        }
        if (reference.irq() == mutant.irq()) {
            std::cerr << "undetected mutation: timer.compare_one_cycle_early\n"; return 1;
        }
        std::cout << "detected timer.compare_one_cycle_early after the first enabled rising edge; counter_sample=" << a << " reference_irq="
                  << reference.irq() << " mutant_irq=" << mutant.irq() << '\n';
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "mutation check: " << e.what() << '\n'; return 2;
    }
}
