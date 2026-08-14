#include "vxi11.hpp"

#include <algorithm>
#include <limits>

namespace vxi11 {
namespace {

constexpr size_t MAX_RPC_RECORD = 64 * 1024;
constexpr uint32_t RPC_CALL = 0;
constexpr uint32_t RPC_REPLY = 1;
constexpr uint32_t MSG_ACCEPTED = 0;
constexpr uint32_t SUCCESS = 0;
constexpr uint32_t PROG_UNAVAIL = 1;
constexpr uint32_t PROG_MISMATCH = 2;
constexpr uint32_t PROC_UNAVAIL = 3;
constexpr uint32_t GARBAGE_ARGS = 4;
constexpr uint32_t IPPROTO_TCP_VALUE = 6;

constexpr uint32_t VXI_NO_ERROR = 0;
constexpr uint32_t VXI_SYNTAX_ERROR = 1;
constexpr uint32_t VXI_INVALID_LINK = 4;
constexpr uint32_t VXI_PARAMETER_ERROR = 5;
constexpr uint32_t VXI_OPERATION_NOT_SUPPORTED = 8;
constexpr uint32_t VXI_DEVICE_LOCKED = 11;
constexpr uint32_t VXI_NO_LOCK_HELD = 12;

constexpr uint32_t OP_FLAG_WAIT_BLOCK = 1;
constexpr uint32_t OP_FLAG_END = 8;
constexpr uint32_t OP_FLAG_TERMCHAR_SET = 128;
constexpr uint32_t RX_REQCNT = 1;
constexpr uint32_t RX_CHR = 2;
constexpr uint32_t RX_END = 4;

class Reader {
public:
    Reader(const std::vector<uint8_t> &data, size_t offset = 0) : data_(data), offset_(offset) {}
    bool u32(uint32_t &value) {
        if (offset_ + 4 > data_.size()) return false;
        value = (static_cast<uint32_t>(data_[offset_]) << 24) |
                (static_cast<uint32_t>(data_[offset_ + 1]) << 16) |
                (static_cast<uint32_t>(data_[offset_ + 2]) << 8) |
                static_cast<uint32_t>(data_[offset_ + 3]);
        offset_ += 4;
        return true;
    }
    bool opaque(std::string &value, size_t max_size = MAX_RPC_RECORD) {
        uint32_t size = 0;
        if (!u32(size) || size > max_size || offset_ + size > data_.size()) return false;
        value.assign(reinterpret_cast<const char *>(data_.data() + offset_), size);
        const size_t padded = (static_cast<size_t>(size) + 3U) & ~size_t{3};
        if (offset_ + padded > data_.size()) return false;
        offset_ += padded;
        return true;
    }
    bool auth() {
        uint32_t flavor = 0;
        std::string body;
        return u32(flavor) && opaque(body, 400);
    }
    size_t offset() const { return offset_; }

private:
    const std::vector<uint8_t> &data_;
    size_t offset_;
};

class Writer {
public:
    void u32(uint32_t value) {
        data_.push_back(static_cast<uint8_t>(value >> 24));
        data_.push_back(static_cast<uint8_t>(value >> 16));
        data_.push_back(static_cast<uint8_t>(value >> 8));
        data_.push_back(static_cast<uint8_t>(value));
    }
    void opaque(const std::string &value) {
        u32(static_cast<uint32_t>(value.size()));
        data_.insert(data_.end(), value.begin(), value.end());
        while ((data_.size() & 3U) != 0) data_.push_back(0);
    }
    void accepted(uint32_t xid, uint32_t status = SUCCESS) {
        u32(xid); u32(RPC_REPLY); u32(MSG_ACCEPTED);
        u32(0); u32(0); // AUTH_NONE verifier
        u32(status);
    }
    std::vector<uint8_t> take() { return std::move(data_); }

private:
    std::vector<uint8_t> data_;
};

std::vector<uint8_t> accepted_error(uint32_t xid, uint32_t status) {
    Writer writer;
    writer.accepted(xid, status);
    return writer.take();
}

std::vector<uint8_t> vxi_error(uint32_t xid, uint32_t error) {
    Writer writer;
    writer.accepted(xid);
    writer.u32(error);
    return writer.take();
}

std::vector<uint8_t> create_link_error(uint32_t xid, uint32_t error) {
    Writer writer;
    writer.accepted(xid); writer.u32(error); writer.u32(0); writer.u32(0); writer.u32(0);
    return writer.take();
}

std::vector<uint8_t> write_error(uint32_t xid, uint32_t error) {
    Writer writer;
    writer.accepted(xid); writer.u32(error); writer.u32(0);
    return writer.take();
}

std::vector<uint8_t> read_error(uint32_t xid, uint32_t error) {
    Writer writer;
    writer.accepted(xid); writer.u32(error); writer.u32(0); writer.opaque({});
    return writer.take();
}

std::vector<uint8_t> read_stb_error(uint32_t xid, uint32_t error) {
    Writer writer;
    writer.accepted(xid); writer.u32(error); writer.u32(0);
    return writer.take();
}

bool valid_link(uint32_t requested, uint32_t active) {
    return active != 0 && requested == active;
}

} // namespace

bool RpcRecordStream::feed(const uint8_t *data, size_t size) {
    if (!valid_) return false;
    input_.insert(input_.end(), data, data + size);
    while (input_.size() >= 4) {
        const uint32_t marker = (static_cast<uint32_t>(input_[0]) << 24) |
                                (static_cast<uint32_t>(input_[1]) << 16) |
                                (static_cast<uint32_t>(input_[2]) << 8) |
                                input_[3];
        const bool last = (marker & 0x80000000U) != 0;
        const size_t length = marker & 0x7FFFFFFFU;
        if (length > MAX_RPC_RECORD || current_.size() + length > MAX_RPC_RECORD) {
            valid_ = false;
            return false;
        }
        if (input_.size() < 4 + length) break;
        current_.insert(current_.end(), input_.begin() + 4, input_.begin() + 4 + length);
        input_.erase(input_.begin(), input_.begin() + 4 + length);
        if (last) {
            ready_.push_back(std::move(current_));
            current_.clear();
        }
    }
    return true;
}

bool RpcRecordStream::pop(std::vector<uint8_t> &record) {
    if (ready_.empty()) return false;
    record = std::move(ready_.front());
    ready_.erase(ready_.begin());
    return true;
}

std::vector<uint8_t> frame_record(const std::vector<uint8_t> &record) {
    std::vector<uint8_t> framed;
    const uint32_t marker = 0x80000000U | static_cast<uint32_t>(record.size());
    framed.reserve(record.size() + 4);
    framed.push_back(static_cast<uint8_t>(marker >> 24));
    framed.push_back(static_cast<uint8_t>(marker >> 16));
    framed.push_back(static_cast<uint8_t>(marker >> 8));
    framed.push_back(static_cast<uint8_t>(marker));
    framed.insert(framed.end(), record.begin(), record.end());
    return framed;
}

RpcDispatcher::RpcDispatcher(Service service, Execute execute) : service_(service), execute_(std::move(execute)) {}

std::vector<uint8_t> RpcDispatcher::dispatch(const std::vector<uint8_t> &call) {
    Reader reader(call);
    uint32_t xid = 0, message_type = 0, rpc_version = 0, program = 0, version = 0, procedure = 0;
    if (!reader.u32(xid) || !reader.u32(message_type) || !reader.u32(rpc_version) ||
        !reader.u32(program) || !reader.u32(version) || !reader.u32(procedure) ||
        !reader.auth() || !reader.auth()) return accepted_error(xid, GARBAGE_ARGS);
    if (message_type != RPC_CALL || rpc_version != 2) return accepted_error(xid, GARBAGE_ARGS);

    const uint32_t expected_program = service_ == Service::PortMapper ? PORTMAP_PROGRAM :
                                      service_ == Service::Core ? DEVICE_CORE_PROGRAM : DEVICE_ASYNC_PROGRAM;
    const uint32_t expected_version = service_ == Service::PortMapper ? PORTMAP_VERSION : DEVICE_VERSION;
    if (program != expected_program) return accepted_error(xid, PROG_UNAVAIL);
    if (version != expected_version) {
        Writer writer;
        writer.accepted(xid, PROG_MISMATCH);
        writer.u32(expected_version); writer.u32(expected_version);
        return writer.take();
    }

    if (service_ == Service::PortMapper) return dispatch_portmap(xid, procedure, call, reader.offset());
    if (service_ == Service::Core) return dispatch_core(xid, procedure, call, reader.offset());
    return dispatch_async(xid, procedure, call, reader.offset());
}

std::vector<uint8_t> RpcDispatcher::dispatch_portmap(uint32_t xid, uint32_t procedure,
                                                     const std::vector<uint8_t> &call, size_t offset) {
    Writer writer;
    if (procedure == 0) { writer.accepted(xid); return writer.take(); }
    if (procedure == 1 || procedure == 2) {
        Reader args(call, offset);
        uint32_t ignored = 0;
        if (!args.u32(ignored) || !args.u32(ignored) || !args.u32(ignored) || !args.u32(ignored))
            return accepted_error(xid, GARBAGE_ARGS);
        writer.accepted(xid); writer.u32(0); return writer.take();
    }
    if (procedure == 3) {
        Reader args(call, offset);
        uint32_t program = 0, version = 0, protocol = 0, port = 0;
        if (!args.u32(program) || !args.u32(version) || !args.u32(protocol) || !args.u32(port))
            return accepted_error(xid, GARBAGE_ARGS);
        uint32_t result = 0;
        if (protocol == IPPROTO_TCP_VALUE && version == DEVICE_VERSION) {
            if (program == DEVICE_CORE_PROGRAM) result = CORE_PORT;
            else if (program == DEVICE_ASYNC_PROGRAM) result = ASYNC_PORT;
        }
        writer.accepted(xid); writer.u32(result); return writer.take();
    }
    if (procedure == 4) { writer.accepted(xid); writer.u32(0); return writer.take(); }
    return accepted_error(xid, PROC_UNAVAIL);
}

std::vector<uint8_t> RpcDispatcher::dispatch_core(uint32_t xid, uint32_t procedure,
                                                  const std::vector<uint8_t> &call, size_t offset) {
    if (procedure == 0) { Writer writer; writer.accepted(xid); return writer.take(); }
    Reader args(call, offset);
    Writer writer;

    if (procedure == 10) { // create_link
        uint32_t client_id = 0, lock_device = 0, lock_timeout = 0;
        std::string device;
        if (!args.u32(client_id) || !args.u32(lock_device) || !args.u32(lock_timeout) || !args.opaque(device, 256))
            return accepted_error(xid, GARBAGE_ARGS);
        if (device.empty()) return create_link_error(xid, VXI_PARAMETER_ERROR);
        if (link_id_ != 0) return create_link_error(xid, VXI_DEVICE_LOCKED);
        link_id_ = client_id == 0 ? 1 : client_id;
        locked_ = lock_device != 0;
        write_buffer_.clear(); read_buffer_.clear();
        writer.accepted(xid); writer.u32(VXI_NO_ERROR); writer.u32(link_id_);
        writer.u32(ASYNC_PORT); writer.u32(1024);
        return writer.take();
    }

    if (procedure == 11) { // device_write
        uint32_t lid = 0, io_timeout = 0, lock_timeout = 0, flags = 0;
        std::string data;
        if (!args.u32(lid) || !args.u32(io_timeout) || !args.u32(lock_timeout) || !args.u32(flags) || !args.opaque(data, 16 * 1024))
            return accepted_error(xid, GARBAGE_ARGS);
        if (!valid_link(lid, link_id_)) return write_error(xid, VXI_INVALID_LINK);
        if (write_buffer_.size() + data.size() > 16 * 1024) return write_error(xid, VXI_PARAMETER_ERROR);
        write_buffer_ += data;
        if ((flags & OP_FLAG_END) != 0) {
            while (!write_buffer_.empty() && (write_buffer_.back() == '\r' || write_buffer_.back() == '\n')) write_buffer_.pop_back();
            read_buffer_ = execute_ ? execute_(write_buffer_) : std::string{};
            write_buffer_.clear();
        }
        writer.accepted(xid); writer.u32(VXI_NO_ERROR); writer.u32(static_cast<uint32_t>(data.size()));
        return writer.take();
    }

    if (procedure == 12) { // device_read
        uint32_t lid = 0, request_size = 0, io_timeout = 0, lock_timeout = 0, flags = 0, term_char = 0;
        if (!args.u32(lid) || !args.u32(request_size) || !args.u32(io_timeout) || !args.u32(lock_timeout) ||
            !args.u32(flags) || !args.u32(term_char)) return accepted_error(xid, GARBAGE_ARGS);
        if (!valid_link(lid, link_id_)) return read_error(xid, VXI_INVALID_LINK);
        if (request_size == 0 || request_size > 1024 * 1024) return read_error(xid, VXI_PARAMETER_ERROR);
        size_t count = std::min<size_t>(request_size, read_buffer_.size());
        uint32_t reason = 0;
        if ((flags & OP_FLAG_TERMCHAR_SET) != 0) {
            const auto found = read_buffer_.find(static_cast<char>(term_char & 0xFFU), 0);
            if (found != std::string::npos && found + 1 <= count) { count = found + 1; reason |= RX_CHR; }
        }
        std::string data = read_buffer_.substr(0, count);
        read_buffer_.erase(0, count);
        if (read_buffer_.empty()) reason |= RX_END;
        else if (count == request_size) reason |= RX_REQCNT;
        writer.accepted(xid); writer.u32(VXI_NO_ERROR); writer.u32(reason); writer.opaque(data);
        return writer.take();
    }

    if (procedure == 13) { // read status byte
        uint32_t lid = 0, flags = 0, lock_timeout = 0, io_timeout = 0;
        if (!args.u32(lid) || !args.u32(flags) || !args.u32(lock_timeout) || !args.u32(io_timeout))
            return accepted_error(xid, GARBAGE_ARGS);
        if (!valid_link(lid, link_id_)) return read_stb_error(xid, VXI_INVALID_LINK);
        writer.accepted(xid); writer.u32(VXI_NO_ERROR); writer.u32(read_buffer_.empty() ? 0 : 16);
        return writer.take();
    }

    if (procedure >= 14 && procedure <= 17) { // trigger, clear, remote, local
        uint32_t lid = 0, flags = 0, lock_timeout = 0, io_timeout = 0;
        if (!args.u32(lid) || !args.u32(flags) || !args.u32(lock_timeout) || !args.u32(io_timeout))
            return accepted_error(xid, GARBAGE_ARGS);
        if (!valid_link(lid, link_id_)) return vxi_error(xid, VXI_INVALID_LINK);
        if (procedure == 15) { write_buffer_.clear(); read_buffer_.clear(); }
        return vxi_error(xid, VXI_NO_ERROR);
    }

    if (procedure == 18) { // lock
        uint32_t lid = 0, flags = 0, lock_timeout = 0;
        if (!args.u32(lid) || !args.u32(flags) || !args.u32(lock_timeout)) return accepted_error(xid, GARBAGE_ARGS);
        if (!valid_link(lid, link_id_)) return vxi_error(xid, VXI_INVALID_LINK);
        if (locked_ && (flags & OP_FLAG_WAIT_BLOCK) == 0) return vxi_error(xid, VXI_DEVICE_LOCKED);
        locked_ = true;
        return vxi_error(xid, VXI_NO_ERROR);
    }

    if (procedure == 19) { // unlock
        uint32_t lid = 0;
        if (!args.u32(lid)) return accepted_error(xid, GARBAGE_ARGS);
        if (!valid_link(lid, link_id_)) return vxi_error(xid, VXI_INVALID_LINK);
        if (!locked_) return vxi_error(xid, VXI_NO_LOCK_HELD);
        locked_ = false;
        return vxi_error(xid, VXI_NO_ERROR);
    }

    if (procedure == 22) {
        writer.accepted(xid); writer.u32(VXI_OPERATION_NOT_SUPPORTED); writer.opaque({});
        return writer.take();
    }
    if (procedure == 20 || procedure == 25 || procedure == 26)
        return vxi_error(xid, VXI_OPERATION_NOT_SUPPORTED);

    if (procedure == 23) { // destroy_link
        uint32_t lid = 0;
        if (!args.u32(lid)) return accepted_error(xid, GARBAGE_ARGS);
        if (!valid_link(lid, link_id_)) return vxi_error(xid, VXI_INVALID_LINK);
        link_id_ = 0; locked_ = false; write_buffer_.clear(); read_buffer_.clear();
        return vxi_error(xid, VXI_NO_ERROR);
    }
    return accepted_error(xid, PROC_UNAVAIL);
}

std::vector<uint8_t> RpcDispatcher::dispatch_async(uint32_t xid, uint32_t procedure,
                                                   const std::vector<uint8_t> &call, size_t offset) {
    if (procedure == 0) { Writer writer; writer.accepted(xid); return writer.take(); }
    if (procedure == 1) {
        Reader args(call, offset);
        uint32_t link = 0;
        if (!args.u32(link)) return accepted_error(xid, GARBAGE_ARGS);
        return vxi_error(xid, VXI_NO_ERROR);
    }
    return accepted_error(xid, PROC_UNAVAIL);
}

} // namespace vxi11
