#include "linde/contract.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <limits>
#include <set>
#include <stdexcept>

namespace linde {
namespace {
std::uint32_t number(const YAML::Node &node, const std::string &where) {
    if (!node || !node.IsScalar()) throw std::runtime_error(where + " must be an integer");
    try {
        const auto value = node.as<std::uint64_t>();
        if (value > std::numeric_limits<std::uint32_t>::max()) throw std::runtime_error(where + " exceeds 32 bits");
        return static_cast<std::uint32_t>(value);
    } catch (const YAML::Exception &e) {
        throw std::runtime_error(where + " must be an unsigned integer: " + e.what());
    }
}
std::string text(const YAML::Node &node, const std::string &where) {
    if (!node || !node.IsScalar()) throw std::runtime_error(where + " must be a string");
    return node.as<std::string>();
}
Access access(const std::string &value) {
    if (value == "rw") return Access::read_write;
    if (value == "ro") return Access::read_only;
    if (value == "wo") return Access::write_only;
    if (value == "w1c") return Access::write_one_clear;
    throw std::runtime_error("unsupported access mode: " + value);
}
void identifier(const std::string &value, const std::string &where) {
    if (value.empty() || !(std::isalpha(static_cast<unsigned char>(value[0])) || value[0] == '_'))
        throw std::runtime_error(where + " is not a valid identifier");
    if (!std::all_of(value.begin(), value.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; }))
        throw std::runtime_error(where + " is not a valid identifier");
}
void keys(const YAML::Node &node, std::initializer_list<const char *> allowed, const std::string &where) {
    std::set<std::string> seen;
    for (const auto &entry : node) {
        const auto key = entry.first.as<std::string>();
        if (!seen.insert(key).second) throw std::runtime_error("duplicate key in " + where + ": " + key);
        const bool known = std::any_of(allowed.begin(), allowed.end(), [&](const char *candidate) { return key == candidate; });
        if (!known) throw std::runtime_error("unsupported key in " + where + ": " + key);
    }
}
std::string access_name(Access mode) {
    switch (mode) {
        case Access::read_write: return "rw";
        case Access::read_only: return "ro";
        case Access::write_only: return "wo";
        case Access::write_one_clear: return "w1c";
    }
    throw std::logic_error("unknown access mode");
}
}

Contract load_contract(const std::filesystem::path &path) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) throw std::runtime_error("cannot read contract: " + path.string());
    if (size > 1024U * 1024U) throw std::runtime_error("contract exceeds 1 MiB limit");
    YAML::Node root;
    try { root = YAML::LoadFile(path.string()); }
    catch (const YAML::Exception &e) { throw std::runtime_error("invalid YAML: " + std::string(e.what())); }
    if (!root.IsMap()) throw std::runtime_error("contract root must be a mapping");
    keys(root, {"version", "device", "data_width", "address_width", "registers"}, "contract");
    Contract result{ text(root["device"], "device"), number(root["version"], "version"),
                     number(root["data_width"], "data_width"), number(root["address_width"], "address_width"), {} };
    identifier(result.device, "device");
    if (result.version != 1U) throw std::runtime_error("unsupported contract version: " + std::to_string(result.version));
    if (result.data_width != 8U && result.data_width != 16U && result.data_width != 32U)
        throw std::runtime_error("data_width must be 8, 16, or 32");
    if (result.address_width == 0U || result.address_width > 32U) throw std::runtime_error("address_width must be in [1, 32]");
    const YAML::Node regs = root["registers"];
    if (!regs || !regs.IsSequence() || regs.size() == 0U || regs.size() > 256U)
        throw std::runtime_error("registers must contain 1 to 256 entries");
    std::set<std::string> names;
    std::set<std::uint32_t> offsets;
    const std::uint64_t max_address = result.address_width == 32U ? (1ULL << 32U) : (1ULL << result.address_width);
    for (std::size_t i = 0; i < regs.size(); ++i) {
        const auto node = regs[i];
        if (!node.IsMap()) throw std::runtime_error("register entry must be a mapping");
        keys(node, {"name", "offset", "access", "reset", "fields"}, "register");
        Register reg{text(node["name"], "register name"), number(node["offset"], "register offset"),
                     access(text(node["access"], "register access")), number(node["reset"], "register reset"), {}};
        identifier(reg.name, "register name");
        if (!names.insert(reg.name).second) throw std::runtime_error("duplicate register name: " + reg.name);
        if (!offsets.insert(reg.offset).second) throw std::runtime_error("duplicate register offset: " + std::to_string(reg.offset));
        const auto bytes = result.data_width / 8U;
        if (reg.offset % bytes != 0U) throw std::runtime_error("unaligned register offset: " + reg.name);
        if (reg.offset >= max_address) throw std::runtime_error("register offset exceeds address_width: " + reg.name);
        if (result.data_width < 32U && reg.reset >= (1U << result.data_width)) throw std::runtime_error("reset value exceeds data_width: " + reg.name);
        const auto fields = node["fields"];
        if (fields) {
            if (!fields.IsSequence() || fields.size() > 256U) throw std::runtime_error("fields must be a sequence of at most 256 entries");
            std::set<std::string> field_names;
            std::uint64_t occupied = 0U;
            for (const auto &field : fields) {
                if (!field.IsMap()) throw std::runtime_error("field entry must be a mapping");
                keys(field, {"name", "lsb", "width"}, "field");
                const auto name = text(field["name"], "field name");
                identifier(name, "field name");
                if (!field_names.insert(name).second) throw std::runtime_error("duplicate field name in " + reg.name + ": " + name);
                const auto lsb = number(field["lsb"], "field lsb");
                const auto width = number(field["width"], "field width");
                if (width == 0U || lsb >= result.data_width || width > result.data_width - lsb)
                    throw std::runtime_error("field bit range exceeds data_width: " + reg.name + "." + name);
                const std::uint64_t mask = ((1ULL << width) - 1ULL) << lsb;
                if ((occupied & mask) != 0U) throw std::runtime_error("overlapping field: " + reg.name + "." + name);
                occupied |= mask;
                reg.fields.push_back({name, lsb, width});
            }
        }
        result.registers.push_back(std::move(reg));
    }
    return result;
}

void generate_contract(const Contract &contract, const std::filesystem::path &directory) {
    std::filesystem::create_directories(directory);
    const auto header = directory / (contract.device + "_regs.h");
    const auto sv = directory / (contract.device + "_regs.svh");
    const auto markdown = directory / (contract.device + "_registers.md");
    const auto json = directory / (contract.device + ".json");
    for (const auto &path : {header, sv, markdown, json})
        if (std::filesystem::exists(path)) throw std::runtime_error("refusing to overwrite: " + path.string());
    std::ofstream h(header), v(sv), md(markdown), js(json);
    if (!h || !v || !md || !js) throw std::runtime_error("cannot create contract output files");
    std::string guard = "LINDE_";
    for (const auto ch : contract.device) guard.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
    guard += "_REGS_H";
    h << "#ifndef " << guard << "\n#define " << guard << "\n#include <stdint.h>\n";
    v << "// Generated from contract version " << contract.version << ".\n";
    md << "# " << contract.device << " register map\n\n| Register | Offset | Access | Reset | Fields |\n|---|---:|---|---:|---|\n";
    js << "{\n  \"version\": " << contract.version << ",\n  \"device\": \"" << contract.device << "\",\n  \"data_width\": " << contract.data_width << ",\n  \"address_width\": " << contract.address_width << ",\n  \"registers\": [\n";
    for (std::size_t i = 0; i < contract.registers.size(); ++i) {
        const auto &reg = contract.registers[i];
        h << "#define LINDE_" << guard.substr(6, guard.size() - 13) << '_' << reg.name << "_OFFSET UINT32_C(0x" << std::hex << reg.offset << std::dec << ")\n";
        h << "#define LINDE_" << guard.substr(6, guard.size() - 13) << '_' << reg.name << "_RESET UINT32_C(0x" << std::hex << reg.reset << std::dec << ")\n";
        v << "localparam logic [" << (contract.address_width - 1U) << ":0] " << contract.device << '_' << reg.name << "_OFFSET = "
          << contract.address_width << "'h" << std::hex << reg.offset << std::dec << ";\n";
        md << '|' << reg.name << "|0x" << std::hex << reg.offset << std::dec << '|' << access_name(reg.access) << "|0x" << std::hex << reg.reset << std::dec << '|';
        for (std::size_t f = 0; f < reg.fields.size(); ++f) {
            const auto &field = reg.fields[f];
            const std::uint64_t mask = ((1ULL << field.width) - 1ULL) << field.lsb;
            h << "#define LINDE_" << guard.substr(6, guard.size() - 13) << '_' << reg.name << '_' << field.name << "_MASK UINT32_C(0x" << std::hex << mask << std::dec << ")\n";
            v << "localparam logic [" << (contract.data_width - 1U) << ":0] " << contract.device << '_' << reg.name << '_' << field.name
              << "_MASK = " << contract.data_width << "'h" << std::hex << mask << std::dec << ";\n";
            if (f) md << ", ";
            md << field.name << "[" << field.lsb + field.width - 1U << ':' << field.lsb << ']';
        }
        md << "|\n";
        js << "    {\"name\": \"" << reg.name << "\", \"offset\": " << reg.offset << ", \"access\": \"" << access_name(reg.access)
           << "\", \"reset\": " << reg.reset << ", \"fields\": [";
        for (std::size_t f = 0; f < reg.fields.size(); ++f) {
            const auto &field = reg.fields[f];
            if (f) js << ", ";
            js << "{\"name\": \"" << field.name << "\", \"lsb\": " << field.lsb << ", \"width\": " << field.width << '}';
        }
        js << "]}" << (i + 1U == contract.registers.size() ? "\n" : ",\n");
    }
    h << "#endif\n";
    js << "  ]\n}\n";
}
}
