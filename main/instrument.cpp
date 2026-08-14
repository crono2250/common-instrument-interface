#include "instrument.hpp"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstdlib>
#include <iomanip>
#include <limits>
#include <sstream>
#include <vector>

namespace instrument {
namespace {

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::string upper(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return value;
}

std::vector<std::string> split(const std::string &value, char delimiter) {
    std::vector<std::string> out;
    std::stringstream stream(value);
    std::string item;
    while (std::getline(stream, item, delimiter)) out.push_back(trim(item));
    return out;
}

bool parse_channel(const std::string &value, unsigned &channel) {
    char *end = nullptr;
    errno = 0;
    const auto parsed = std::strtoul(value.c_str(), &end, 10);
    if (errno || end == value.c_str() || *end != '\0' || parsed > 31) return false;
    channel = static_cast<unsigned>(parsed);
    return true;
}

bool parse_i32(const std::string &value, int32_t &result) {
    char *end = nullptr;
    errno = 0;
    const long long parsed = std::strtoll(value.c_str(), &end, 0);
    if (errno || end == value.c_str() || *end != '\0' ||
        parsed < std::numeric_limits<int32_t>::min() || parsed > std::numeric_limits<int32_t>::max()) return false;
    result = static_cast<int32_t>(parsed);
    return true;
}

bool parse_u32(const std::string &value, uint32_t &result) {
    if (!value.empty() && value.front() == '-') return false;
    char *end = nullptr;
    errno = 0;
    const unsigned long long parsed = std::strtoull(value.c_str(), &end, 0);
    if (errno || end == value.c_str() || *end != '\0' || parsed > std::numeric_limits<uint32_t>::max()) return false;
    result = static_cast<uint32_t>(parsed);
    return true;
}

bool parse_double(const std::string &value, double &result) {
    char *end = nullptr;
    errno = 0;
    result = std::strtod(value.c_str(), &end);
    return !(errno || end == value.c_str() || *end != '\0');
}

std::pair<std::string, std::string> header_and_args(const std::string &command) {
    const auto pos = command.find_first_of(" \t");
    if (pos == std::string::npos) return {upper(command), {}};
    return {upper(command.substr(0, pos)), trim(command.substr(pos + 1))};
}

} // namespace

ScpiEngine::ScpiEngine(Device &device) : device_(device) {}

void ScpiEngine::set_error(int code, const char *text) {
    if (error_code_ == 0) { error_code_ = code; error_text_ = text; }
}

std::string ScpiEngine::execute(const std::string &program_message) {
    std::string response;
    for (const auto &command : split(program_message, ';')) {
        if (command.empty()) continue;
        auto part = execute_one(command);
        if (!part.empty()) {
            if (!response.empty()) response += ';';
            response += part;
        }
    }
    if (!response.empty()) response += '\n';
    return response;
}

std::string ScpiEngine::execute_one(const std::string &command) {
    const auto [header, args_text] = header_and_args(trim(command));
    const auto args = split(args_text, ',');

    if (header == "*IDN?") return device_.identity();
    if (header == "*CLS") { error_code_ = 0; error_text_ = "No error"; return {}; }
    if (header == "*OPC?") return "1";
    if (header == "SYST:ERR?" || header == "SYSTEM:ERROR?") {
        std::ostringstream out;
        out << error_code_ << ",\"" << error_text_ << "\"";
        error_code_ = 0; error_text_ = "No error";
        return out.str();
    }

    unsigned channel = 0;
    if (args.empty() || !parse_channel(args[0], channel)) { set_error(-222, "Data out of range"); return {}; }

    if (header == "GPIO:DIR" || header == "GPIO:DIRECTION") {
        if (args.size() != 2) { set_error(-109, "Missing parameter"); return {}; }
        const auto value = upper(args[1]);
        if (!device_.gpio_config(channel, value == "OUT" || value == "OUTPUT" ? GpioDirection::Output : GpioDirection::Input))
            set_error(-222, "Data out of range");
        return {};
    }
    if (header == "GPIO:POL" || header == "GPIO:POLARITY") {
        if (args.size() != 2) { set_error(-109, "Missing parameter"); return {}; }
        const auto value = upper(args[1]);
        if (value != "NORM" && value != "NORMAL" && value != "INV" && value != "INVERTED") { set_error(-224, "Illegal parameter value"); return {}; }
        if (!device_.gpio_polarity(channel, value[0] == 'I' ? GpioPolarity::Inverted : GpioPolarity::Normal)) set_error(-222, "Data out of range");
        return {};
    }
    if (header == "GPIO:OUT" || header == "GPIO:OUTPUT") {
        if (args.size() != 2) { set_error(-109, "Missing parameter"); return {}; }
        const auto value = upper(args[1]);
        if (value != "0" && value != "1" && value != "LOW" && value != "HIGH") { set_error(-224, "Illegal parameter value"); return {}; }
        if (!device_.gpio_write(channel, value == "1" || value == "HIGH")) set_error(-221, "Settings conflict");
        return {};
    }
    if (header == "GPIO:IN?" || header == "GPIO:INPUT?") {
        bool value = false;
        if (!device_.gpio_read(channel, value)) { set_error(-222, "Data out of range"); return {}; }
        return value ? "1" : "0";
    }
    if (header == "DATA:INT32") {
        int32_t value;
        if (args.size() != 2 || !parse_i32(args[1], value)) { set_error(-222, "Data out of range"); return {}; }
        if (!device_.set_i32(channel, value)) set_error(-222, "Data out of range");
        return {};
    }
    if (header == "DATA:INT32?") {
        int32_t value;
        if (!device_.get_i32(channel, value)) { set_error(-222, "Data out of range"); return {}; }
        return std::to_string(value);
    }
    if (header == "DATA:UINT32") {
        uint32_t value;
        if (args.size() != 2 || !parse_u32(args[1], value)) { set_error(-222, "Data out of range"); return {}; }
        if (!device_.set_u32(channel, value)) set_error(-222, "Data out of range");
        return {};
    }
    if (header == "DATA:UINT32?") {
        uint32_t value;
        if (!device_.get_u32(channel, value)) { set_error(-222, "Data out of range"); return {}; }
        return std::to_string(value);
    }
    if (header == "ANALOG:VALUE") {
        double value;
        if (args.size() != 2 || !parse_double(args[1], value)) { set_error(-128, "Numeric data error"); return {}; }
        if (!device_.set_analog(channel, value)) set_error(-222, "Data out of range");
        return {};
    }
    if (header == "ANALOG:VALUE?") {
        double value;
        if (!device_.get_analog(channel, value)) { set_error(-222, "Data out of range"); return {}; }
        std::ostringstream out; out << std::setprecision(9) << value; return out.str();
    }

    set_error(-113, "Undefined header");
    return {};
}

} // namespace instrument
