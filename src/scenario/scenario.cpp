#include "linde/scenario.hpp"
#include "linde/timer_model.hpp"
#include "linde/timer_sim.hpp"
#include "linde_timer.h"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>

namespace linde {
namespace {
std::uint32_t number(const YAML::Node &node, const std::string &where) {
    if (!node || !node.IsScalar()) throw std::runtime_error(where + " must be an integer");
    try {
        const auto value = node.as<std::uint64_t>();
        if (value > std::numeric_limits<std::uint32_t>::max()) throw std::runtime_error(where + " exceeds 32 bits");
        return static_cast<std::uint32_t>(value);
    } catch (const YAML::Exception &e) { throw std::runtime_error(where + " must be an unsigned integer: " + e.what()); }
}
std::string text(const YAML::Node &node, const std::string &where) {
    if (!node || !node.IsScalar()) throw std::runtime_error(where + " must be a string");
    return node.as<std::string>();
}
bool boolean(const YAML::Node &node, const std::string &where) {
    if (!node || !node.IsScalar()) throw std::runtime_error(where + " must be a boolean");
    try { return node.as<bool>(); }
    catch (const YAML::Exception &e) { throw std::runtime_error(where + " must be true or false: " + e.what()); }
}
std::uint32_t offset(const std::string &name) {
    if (name == "CONTROL") return LINDE_TIMER_CONTROL;
    if (name == "COUNTER") return LINDE_TIMER_COUNTER;
    if (name == "COMPARE") return LINDE_TIMER_COMPARE;
    if (name == "IRQ_STATUS") return LINDE_TIMER_IRQ;
    throw std::runtime_error("unknown timer register: " + name);
}
void validate_map(const YAML::Node &node, std::initializer_list<const char *> allowed, const std::string &where) {
    if (!node.IsMap()) throw std::runtime_error(where + " must be a mapping");
    std::set<std::string> seen;
    for (const auto &entry : node) {
        const auto key = entry.first.as<std::string>();
        if (!seen.insert(key).second) throw std::runtime_error("duplicate key in " + where + ": " + key);
        bool found = false;
        for (const auto *candidate : allowed) if (key == candidate) found = true;
        if (!found) throw std::runtime_error("unsupported " + where + " key: " + key);
    }
}
void check_complexity(const YAML::Node &node, std::uint32_t depth, std::uint32_t &count) {
    if (depth > 32U || ++count > 50000U) throw std::runtime_error("scenario nesting or node count exceeds limit");
    if (node.IsSequence()) for (const auto &child : node) check_complexity(child, depth + 1U, count);
    else if (node.IsMap()) for (const auto &entry : node) {
        check_complexity(entry.first, depth + 1U, count);
        check_complexity(entry.second, depth + 1U, count);
    }
}
}

Scenario load_scenario(const std::filesystem::path &path) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) throw std::runtime_error("cannot read scenario: " + path.string());
    if (size > 1024U * 1024U) throw std::runtime_error("scenario exceeds 1 MiB limit");
    YAML::Node root;
    try { root = YAML::LoadFile(path.string()); }
    catch (const YAML::Exception &e) { throw std::runtime_error("invalid scenario YAML: " + std::string(e.what())); }
    std::uint32_t node_count = 0U;
    check_complexity(root, 0U, node_count);
    validate_map(root, {"version", "device", "seed", "steps"}, "scenario");
    Scenario result{text(root["device"], "device"), number(root["version"], "scenario version"), {}};
    if (result.version != 1U) throw std::runtime_error("unsupported scenario version");
    if (result.device != "timer") throw std::runtime_error("scenario backend currently supports timer only");
    const auto steps = root["steps"];
    if (!steps || !steps.IsSequence() || steps.size() == 0U || steps.size() > 100000U)
        throw std::runtime_error("steps must contain 1 to 100000 operations");
    std::uint64_t cycles = 0;
    for (const auto &node : steps) {
        if (!node.IsMap() || node.size() != 1U) throw std::runtime_error("each scenario step must contain exactly one operation");
        const auto entry = *node.begin();
        const auto key = entry.first.as<std::string>();
        const auto value = entry.second;
        ScenarioStep step{};
        if (key == "reset") {
            step.kind = ScenarioStep::Kind::reset;
            step.expected = boolean(value, "reset");
            if (!step.expected) throw std::runtime_error("reset operation only accepts true");
        } else if (key == "tick") {
            step.kind = ScenarioStep::Kind::tick;
            step.cycles = number(value, "tick count");
            if (step.cycles == 0U || step.cycles > 1000000U) throw std::runtime_error("tick count must be in [1, 1000000]");
            cycles += step.cycles;
        } else if (key == "expect_irq") {
            step.kind = ScenarioStep::Kind::expect_irq;
            step.expected = boolean(value, "expect_irq");
        } else if (key == "write" || key == "read") {
            validate_map(value, key == "write" ? std::initializer_list<const char *>{"register", "value"} : std::initializer_list<const char *>{"register", "expect"}, key);
            step.kind = key == "write" ? ScenarioStep::Kind::write : ScenarioStep::Kind::read;
            step.register_name = text(value["register"], "register");
            (void)offset(step.register_name);
            if (key == "write") step.value = number(value["value"], "write value");
            else if (value["expect"]) { step.value = number(value["expect"], "expected read value"); step.has_expected_value = true; }
            ++cycles;
        } else if (key == "driver") {
            step.kind = ScenarioStep::Kind::driver;
            validate_map(value, {"operation", "value"}, "driver");
            step.driver_name = text(value["operation"], "driver operation");
            if (step.driver_name == "set_compare") step.value = number(value["value"], "driver value");
            else if (step.driver_name != "start" && step.driver_name != "stop" && step.driver_name != "ack_irq" && step.driver_name != "read_counter" && step.driver_name != "irq_pending")
                throw std::runtime_error("unsupported timer driver operation: " + step.driver_name);
            else if (value["value"]) throw std::runtime_error("driver value is only valid for set_compare");
            ++cycles;
        } else throw std::runtime_error("unsupported scenario operation: " + key);
        result.steps.push_back(std::move(step));
        if (cycles > 1000000U) throw std::runtime_error("scenario exceeds 1000000 simulated cycles");
    }
    return result;
}

ScenarioOutcome evaluate_timer_scenario(const Scenario &scenario) {
    TimerPair pair;
    const struct linde_bus model_bus{&pair.model, model_read, model_write};
    const struct linde_bus rtl_bus{&pair.rtl, rtl_read, rtl_write};
    for (std::size_t i = 0; i < scenario.steps.size(); ++i) {
        const auto &step = scenario.steps[i];
        int a = LINDE_OK, b = LINDE_OK;
        std::uint32_t av = 0, bv = 0;
        if (step.kind == ScenarioStep::Kind::reset) { pair.model.reset(); pair.rtl.reset(); }
        else if (step.kind == ScenarioStep::Kind::tick) { for (std::uint32_t n = 0; n < step.cycles; ++n) pair.model.tick(); pair.rtl.tick(step.cycles); }
        else if (step.kind == ScenarioStep::Kind::expect_irq) {
            if (pair.model.irq() != step.expected || pair.rtl.irq() != step.expected) {
                return {false, false, i, "expectation:irq", "IRQ expectation failed"};
            }
        } else if (step.kind == ScenarioStep::Kind::write) {
            const auto address = offset(step.register_name);
            a = model_bus.write32(model_bus.context, address, step.value);
            b = rtl_bus.write32(rtl_bus.context, address, step.value);
        } else if (step.kind == ScenarioStep::Kind::read) {
            const auto address = offset(step.register_name);
            a = model_bus.read32(model_bus.context, address, &av);
            b = rtl_bus.read32(rtl_bus.context, address, &bv);
            if (a == LINDE_OK && step.has_expected_value && (av != step.value || bv != step.value)) {
                return {false, false, i, "expectation:" + step.register_name,
                        "read expectation failed (expected 0x" + [&] { std::ostringstream out; out << std::hex << step.value; return out.str(); }() + ")"};
            }
        } else {
            if (step.driver_name == "start") { a = linde_timer_start(&model_bus); b = linde_timer_start(&rtl_bus); }
            else if (step.driver_name == "stop") { a = linde_timer_stop(&model_bus); b = linde_timer_stop(&rtl_bus); }
            else if (step.driver_name == "set_compare") { a = linde_timer_set_compare(&model_bus, step.value); b = linde_timer_set_compare(&rtl_bus, step.value); }
            else if (step.driver_name == "ack_irq") { a = linde_timer_ack_irq(&model_bus); b = linde_timer_ack_irq(&rtl_bus); }
            else if (step.driver_name == "read_counter") { a = linde_timer_read_counter(&model_bus, &av); b = linde_timer_read_counter(&rtl_bus, &bv); }
            else if (step.driver_name == "irq_pending") {
                int ai = 0, bi = 0;
                a = linde_timer_irq_pending(&model_bus, &ai); b = linde_timer_irq_pending(&rtl_bus, &bi);
                av = static_cast<std::uint32_t>(ai); bv = static_cast<std::uint32_t>(bi);
            }
        }
        if (a != b || (a == LINDE_OK && av != bv && (step.kind == ScenarioStep::Kind::read || step.driver_name == "read_counter" || step.driver_name == "irq_pending"))) {
            std::string resource = step.kind == ScenarioStep::Kind::read || step.kind == ScenarioStep::Kind::write ? step.register_name : step.driver_name;
            if (a != b)
                return {false, true, i, "bus_status:" + resource + ':' + std::to_string(a) + ':' + std::to_string(b), "model and RTL bus results differ"};
            return {false, true, i, "read_value:" + resource + ':' + std::to_string(av) + ':' + std::to_string(bv), "model and RTL read values differ"};
        }
        if (a != LINDE_OK) return {false, false, i, "scenario_error", "bus operation failed"};
        if (pair.model.irq() != pair.rtl.irq())
            return {false, true, i, "irq:" + std::to_string(pair.model.irq()) + ':' + std::to_string(pair.rtl.irq()), "model and RTL IRQ differ"};
    }
    return {true, false, scenario.steps.size(), {}, "scenario matched"};
}

int run_timer_scenario(const Scenario &scenario) {
    const auto result = evaluate_timer_scenario(scenario);
    if (!result.passed) {
        std::cerr << "scenario step " << result.step << ": " << result.message << '\n';
        return 1;
    }
    std::cout << "scenario " << scenario.device << ": " << scenario.steps.size() << " steps matched\n";
    return 0;
}

ReductionResult reduce_scenario(const Scenario &scenario,
    const std::function<std::optional<std::string>(const Scenario &)> &failure_runner,
    std::size_t attempt_budget) {
    if (attempt_budget == 0U || attempt_budget > 10000U) throw std::runtime_error("reduction budget must be in [1, 10000]");
    const auto original_signature = failure_runner(scenario);
    if (!original_signature) throw std::runtime_error("input scenario does not reproduce a differential failure");
    Scenario current = scenario;
    std::size_t attempts = 0U;
    std::size_t partitions = 2U;
    while (current.steps.size() >= 2U && attempts < attempt_budget) {
        const auto chunk = (current.steps.size() + partitions - 1U) / partitions;
        bool reduced = false;
        for (std::size_t begin = 0U; begin < current.steps.size() && attempts < attempt_budget; begin += chunk) {
            Scenario candidate = current;
            const auto end = std::min(current.steps.size(), begin + chunk);
            candidate.steps.erase(candidate.steps.begin() + static_cast<std::ptrdiff_t>(begin),
                                  candidate.steps.begin() + static_cast<std::ptrdiff_t>(end));
            ++attempts;
            const auto signature = failure_runner(candidate);
            if (signature && *signature == *original_signature) {
                current = std::move(candidate);
                partitions = std::max<std::size_t>(2U, partitions - 1U);
                reduced = true;
                break;
            }
        }
        if (reduced) continue;
        if (partitions >= current.steps.size()) break;
        partitions = std::min(current.steps.size(), partitions * 2U);
    }
    const auto final_signature = failure_runner(current);
    if (!final_signature || *final_signature != *original_signature) throw std::runtime_error("reduced scenario lost its original failure signature");
    return {std::move(current), *original_signature, attempts};
}

void write_scenario(const Scenario &scenario, const std::filesystem::path &path) {
    if (std::filesystem::exists(path)) throw std::runtime_error("refusing to overwrite scenario: " + path.string());
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    YAML::Emitter out;
    out << YAML::BeginMap << YAML::Key << "version" << YAML::Value << scenario.version
        << YAML::Key << "device" << YAML::Value << scenario.device
        << YAML::Key << "steps" << YAML::Value << YAML::BeginSeq;
    for (const auto &step : scenario.steps) {
        out << YAML::BeginMap;
        switch (step.kind) {
            case ScenarioStep::Kind::reset: out << YAML::Key << "reset" << YAML::Value << true; break;
            case ScenarioStep::Kind::tick: out << YAML::Key << "tick" << YAML::Value << step.cycles; break;
            case ScenarioStep::Kind::expect_irq: out << YAML::Key << "expect_irq" << YAML::Value << step.expected; break;
            case ScenarioStep::Kind::read:
            case ScenarioStep::Kind::write:
                out << YAML::Key << (step.kind == ScenarioStep::Kind::read ? "read" : "write") << YAML::Value << YAML::BeginMap
                    << YAML::Key << "register" << YAML::Value << step.register_name;
                if (step.kind == ScenarioStep::Kind::write) out << YAML::Key << "value" << YAML::Value << step.value;
                else if (step.has_expected_value) out << YAML::Key << "expect" << YAML::Value << step.value;
                out << YAML::EndMap;
                break;
            case ScenarioStep::Kind::driver:
                out << YAML::Key << "driver" << YAML::Value << YAML::BeginMap
                    << YAML::Key << "operation" << YAML::Value << step.driver_name;
                if (step.driver_name == "set_compare") out << YAML::Key << "value" << YAML::Value << step.value;
                out << YAML::EndMap;
                break;
        }
        out << YAML::EndMap;
    }
    out << YAML::EndSeq << YAML::EndMap;
    if (!out.good()) throw std::runtime_error("could not serialize reduced scenario");
    std::ofstream stream(path, std::ios::binary | std::ios::out);
    if (!stream) throw std::runtime_error("cannot create reduced scenario: " + path.string());
    stream << out.c_str() << '\n';
    stream.flush();
    if (!stream) throw std::runtime_error("failed writing reduced scenario: " + path.string());
}
}
