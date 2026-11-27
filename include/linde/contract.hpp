#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace linde {
enum class Access { read_write, read_only, write_only, write_one_clear };
struct Field { std::string name; std::uint32_t lsb; std::uint32_t width; };
struct Register { std::string name; std::uint32_t offset; Access access; std::uint32_t reset; std::vector<Field> fields; };
struct Contract { std::string device; std::uint32_t version; std::uint32_t data_width; std::uint32_t address_width; std::vector<Register> registers; };
Contract load_contract(const std::filesystem::path &path);
void generate_contract(const Contract &contract, const std::filesystem::path &directory);
}
