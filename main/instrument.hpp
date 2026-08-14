#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace instrument {

enum class GpioDirection { Input, Output };
enum class GpioPolarity { Normal, Inverted };

class Device {
public:
    virtual ~Device() = default;
    virtual std::string identity() const = 0;
    virtual bool gpio_config(unsigned channel, GpioDirection direction) = 0;
    virtual bool gpio_polarity(unsigned channel, GpioPolarity polarity) = 0;
    virtual bool gpio_write(unsigned channel, bool logical_level) = 0;
    virtual bool gpio_read(unsigned channel, bool &logical_level) const = 0;
    virtual bool set_i32(unsigned channel, int32_t value) = 0;
    virtual bool get_i32(unsigned channel, int32_t &value) const = 0;
    virtual bool set_u32(unsigned channel, uint32_t value) = 0;
    virtual bool get_u32(unsigned channel, uint32_t &value) const = 0;
    virtual bool set_analog(unsigned channel, double value) = 0;
    virtual bool get_analog(unsigned channel, double &value) const = 0;
};

class ScpiEngine {
public:
    explicit ScpiEngine(Device &device);
    std::string execute(const std::string &program_message);

private:
    Device &device_;
    int error_code_ = 0;
    std::string error_text_ = "No error";
    void set_error(int code, const char *text);
    std::string execute_one(const std::string &command);
};

} // namespace instrument
