#pragma once
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace linde {
struct ScenarioStep {
    enum class Kind { reset, read, write, tick, expect_irq, driver } kind;
    std::string register_name;
    std::string driver_name;
    std::uint32_t value{};
    std::uint32_t cycles{};
    bool expected{};
    bool has_expected_value{};
};
struct Scenario { std::string device; std::uint32_t version; std::vector<ScenarioStep> steps; };
struct ScenarioOutcome { bool passed; bool differential; std::size_t step; std::string signature; std::string message; };
struct ReductionResult { Scenario reduced; std::string signature; std::size_t attempts; };
Scenario load_scenario(const std::filesystem::path &path);
ScenarioOutcome evaluate_timer_scenario(const Scenario &scenario);
int run_timer_scenario(const Scenario &scenario);
ReductionResult reduce_scenario(const Scenario &scenario,
    const std::function<std::optional<std::string>(const Scenario &)> &failure_runner,
    std::size_t attempt_budget);
void write_scenario(const Scenario &scenario, const std::filesystem::path &path);
}
