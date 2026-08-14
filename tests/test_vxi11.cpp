#include "vxi11.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {

void put_u32(std::vector<uint8_t> &out, uint32_t value) {
    out.push_back(static_cast<uint8_t>(value >> 24));
    out.push_back(static_cast<uint8_t>(value >> 16));
    out.push_back(static_cast<uint8_t>(value >> 8));
    out.push_back(static_cast<uint8_t>(value));
}

void put_opaque(std::vector<uint8_t> &out, const std::string &value) {
    put_u32(out, static_cast<uint32_t>(value.size()));
    out.insert(out.end(), value.begin(), value.end());
    while ((out.size() & 3U) != 0) out.push_back(0);
}

uint32_t get_u32(const std::vector<uint8_t> &data, size_t &offset) {
    assert(offset + 4 <= data.size());
    const uint32_t value = (static_cast<uint32_t>(data[offset]) << 24) |
                           (static_cast<uint32_t>(data[offset + 1]) << 16) |
                           (static_cast<uint32_t>(data[offset + 2]) << 8) |
                           data[offset + 3];
    offset += 4;
    return value;
}

std::string get_opaque(const std::vector<uint8_t> &data, size_t &offset) {
    const auto size = get_u32(data, offset);
    assert(offset + size <= data.size());
    std::string value(reinterpret_cast<const char *>(data.data() + offset), size);
    offset += (size + 3U) & ~size_t{3};
    return value;
}

std::vector<uint8_t> rpc_call(uint32_t xid, uint32_t program, uint32_t version,
                              uint32_t procedure, const std::vector<uint8_t> &arguments = {}) {
    std::vector<uint8_t> call;
    put_u32(call, xid); put_u32(call, 0); put_u32(call, 2);
    put_u32(call, program); put_u32(call, version); put_u32(call, procedure);
    put_u32(call, 0); put_u32(call, 0); // credential AUTH_NONE
    put_u32(call, 0); put_u32(call, 0); // verifier AUTH_NONE
    call.insert(call.end(), arguments.begin(), arguments.end());
    return call;
}

size_t check_success(const std::vector<uint8_t> &reply, uint32_t xid) {
    size_t offset = 0;
    assert(get_u32(reply, offset) == xid);
    assert(get_u32(reply, offset) == 1); // REPLY
    assert(get_u32(reply, offset) == 0); // MSG_ACCEPTED
    assert(get_u32(reply, offset) == 0); // AUTH_NONE
    assert(get_u32(reply, offset) == 0); // verifier length
    assert(get_u32(reply, offset) == 0); // SUCCESS
    return offset;
}

} // namespace

int main() {
    vxi11::RpcDispatcher portmap(vxi11::Service::PortMapper);
    std::vector<uint8_t> mapping;
    put_u32(mapping, vxi11::DEVICE_CORE_PROGRAM); put_u32(mapping, 1); put_u32(mapping, 6); put_u32(mapping, 0);
    auto reply = portmap.dispatch(rpc_call(1, vxi11::PORTMAP_PROGRAM, 2, 3, mapping));
    auto offset = check_success(reply, 1);
    assert(get_u32(reply, offset) == vxi11::CORE_PORT);

    mapping.clear();
    put_u32(mapping, vxi11::DEVICE_ASYNC_PROGRAM); put_u32(mapping, 1); put_u32(mapping, 6); put_u32(mapping, 0);
    reply = portmap.dispatch(rpc_call(2, vxi11::PORTMAP_PROGRAM, 2, 3, mapping));
    offset = check_success(reply, 2);
    assert(get_u32(reply, offset) == vxi11::ASYNC_PORT);

    std::string executed;
    vxi11::RpcDispatcher core(vxi11::Service::Core, [&](const std::string &command) {
        executed = command;
        return std::string("ACME,MODEL,SN,1.0\n");
    });
    std::vector<uint8_t> create;
    put_u32(create, 42); put_u32(create, 0); put_u32(create, 1000); put_opaque(create, "inst0");
    reply = core.dispatch(rpc_call(3, vxi11::DEVICE_CORE_PROGRAM, 1, 10, create));
    offset = check_success(reply, 3);
    assert(get_u32(reply, offset) == 0);
    assert(get_u32(reply, offset) == 42);
    assert(get_u32(reply, offset) == vxi11::ASYNC_PORT);
    assert(get_u32(reply, offset) == 1024);

    std::vector<uint8_t> write;
    put_u32(write, 42); put_u32(write, 1000); put_u32(write, 1000); put_u32(write, 8);
    put_opaque(write, "*IDN?\n");
    reply = core.dispatch(rpc_call(4, vxi11::DEVICE_CORE_PROGRAM, 1, 11, write));
    offset = check_success(reply, 4);
    assert(get_u32(reply, offset) == 0);
    assert(get_u32(reply, offset) == 6);
    assert(executed == "*IDN?");

    std::vector<uint8_t> read;
    put_u32(read, 42); put_u32(read, 256); put_u32(read, 1000); put_u32(read, 1000);
    put_u32(read, 128); put_u32(read, '\n');
    reply = core.dispatch(rpc_call(5, vxi11::DEVICE_CORE_PROGRAM, 1, 12, read));
    offset = check_success(reply, 5);
    assert(get_u32(reply, offset) == 0);
    assert(get_u32(reply, offset) == (2 | 4));
    assert(get_opaque(reply, offset) == "ACME,MODEL,SN,1.0\n");

    const auto framed = vxi11::frame_record(rpc_call(6, vxi11::DEVICE_CORE_PROGRAM, 1, 0));
    vxi11::RpcRecordStream stream;
    assert(stream.feed(framed.data(), 3));
    assert(stream.feed(framed.data() + 3, framed.size() - 3));
    std::vector<uint8_t> unframed;
    assert(stream.pop(unframed));
    assert(unframed.size() + 4 == framed.size());

    // One RPC record split into two ONC RPC record-marking fragments.
    const std::vector<uint8_t> payload{'a', 'b', 'c', 'd', 'e', 'f'};
    std::vector<uint8_t> fragmented;
    put_u32(fragmented, 2); fragmented.insert(fragmented.end(), payload.begin(), payload.begin() + 2);
    put_u32(fragmented, 0x80000004U); fragmented.insert(fragmented.end(), payload.begin() + 2, payload.end());
    vxi11::RpcRecordStream fragment_stream;
    assert(fragment_stream.feed(fragmented.data(), fragmented.size()));
    assert(fragment_stream.pop(unframed));
    assert(unframed == payload);

    std::cout << "All VXI-11 tests passed\n";
}
