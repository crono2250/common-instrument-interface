#include "instrument.hpp"

#include <array>
#include <cassert>
#include <iostream>

class FakeDevice final : public instrument::Device {
public:
    std::string identity() const override { return "ACME,MODEL,SN,1.0"; }
    bool gpio_config(unsigned c, instrument::GpioDirection d) override { if (c >= 8) return false; dir[c] = d; return true; }
    bool gpio_polarity(unsigned c, instrument::GpioPolarity p) override { if (c >= 8) return false; pol[c] = p; return true; }
    bool gpio_write(unsigned c, bool v) override { if (c >= 8 || dir[c] != instrument::GpioDirection::Output) return false; gpio[c] = v; return true; }
    bool gpio_read(unsigned c, bool &v) const override { if (c >= 8) return false; v = gpio[c]; return true; }
    bool set_i32(unsigned c, int32_t v) override { if (c >= 4) return false; si[c] = v; return true; }
    bool get_i32(unsigned c, int32_t &v) const override { if (c >= 4) return false; v = si[c]; return true; }
    bool set_u32(unsigned c, uint32_t v) override { if (c >= 4) return false; ui[c] = v; return true; }
    bool get_u32(unsigned c, uint32_t &v) const override { if (c >= 4) return false; v = ui[c]; return true; }
    bool set_analog(unsigned c, double v) override { if (c >= 2) return false; analog[c] = v; return true; }
    bool get_analog(unsigned c, double &v) const override { if (c >= 2) return false; v = analog[c]; return true; }
    std::array<instrument::GpioDirection, 8> dir{};
    std::array<instrument::GpioPolarity, 8> pol{};
    std::array<bool, 8> gpio{};
    std::array<int32_t, 4> si{};
    std::array<uint32_t, 4> ui{};
    std::array<double, 2> analog{};
};

int main() {
    FakeDevice device;
    instrument::ScpiEngine parser(device);
    assert(parser.execute("*IDN?") == "ACME,MODEL,SN,1.0\n");
    assert(parser.execute("GPIO:DIR 0,OUT;GPIO:OUT 0,HIGH;GPIO:IN? 0") == "1\n");
    assert(parser.execute("GPIO:POL 0,INV;GPIO:IN? 0") == "1\n"); // fake stores logical values
    assert(parser.execute("DATA:INT32 1,-2147483648;DATA:INT32? 1") == "-2147483648\n");
    assert(parser.execute("DATA:UINT32 2,0xFFFFFFFF;DATA:UINT32? 2") == "4294967295\n");
    assert(parser.execute("ANALOG:VALUE 1,3.3;ANALOG:VALUE? 1") == "3.3\n");
    parser.execute("DATA:UINT32 1,-1");
    assert(parser.execute("SYST:ERR?") == "-222,\"Data out of range\"\n");
    parser.execute("BOGUS");
    assert(parser.execute("*CLS;SYST:ERR?") == "0,\"No error\"\n");
    std::cout << "All SCPI tests passed\n";
}
