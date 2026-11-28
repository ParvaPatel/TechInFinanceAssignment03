// This file was generated with the help of Claude Code.
//
// RtlBoard: runs the Verilog that Bambu generated from market_maker_top,
// under Verilator, with the same arguments and results as the C++ function.
//
// Bambu's default ("minimal") interface turns every pointer or array argument
// into a 32-bit address: the block reads the message and writes the orders
// over a memory bus (Mout_* out, M_* in) with one or more channels, each able
// to make one access per cycle. RtlBoard is that memory:
//   - It holds the pointer arguments (the message, the orders, the order
//     sizes and count, and the status outputs) at fixed addresses starting
//     at kBase (where Bambu's own testbenches put external
//     memory; the block's internal memories sit below it and answer their own
//     addresses on the same bus).
//   - It answers each read and write one cycle after the request
//     (M_DataRdy, with the data for a read). The generated block expects
//     exactly that latency.
//
// A call: present the arguments (the scalars, such as kind, credit, and halt,
// are input ports; the pointers are addresses in this memory), pulse
// start_port for one cycle, clock until done_port, then read the results
// back out of memory. The cycles from start to done are the event's latency.
#pragma once

#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <vector>

#include "Vmarket_maker_top.h"

// Bambu's bus has one or more channels, packed side by side in each port
// (with one channel, a port is a plain integer; with more, Verilator may
// make it a VlWide array of 32-bit words). These read and write one
// channel's bits either way.
namespace rtl_bits {

template <typename T>
std::uint64_t Get(const T& port, int low, int width) {
    const auto value = static_cast<std::uint64_t>(port) >> low;
    return width >= 64 ? value : value & ((std::uint64_t{1} << width) - 1);
}

template <std::size_t kWords>
std::uint64_t Get(const VlWide<kWords>& port, int low, int width) {
    std::uint64_t value = 0;
    for (int bit = 0; bit < width; ++bit) {
        const int index = low + bit;
        value |= std::uint64_t{(port[index / 32] >> (index % 32)) & 1u} << bit;
    }
    return value;
}

template <typename T>
void Set(T& port, int low, int width, std::uint64_t value) {
    for (int bit = 0; bit < width; ++bit) {
        const T mask = static_cast<T>(T{1} << (low + bit));
        port = static_cast<T>(((value >> bit) & 1) ? (port | mask) : (port & ~mask));
    }
}

template <std::size_t kWords>
void Set(VlWide<kWords>& port, int low, int width, std::uint64_t value) {
    for (int bit = 0; bit < width; ++bit) {
        const int index = low + bit;
        const std::uint32_t mask = 1u << (index % 32);
        port[index / 32] = ((value >> bit) & 1) ? (port[index / 32] | mask) : (port[index / 32] & ~mask);
    }
}

}  // namespace rtl_bits

class RtlBoard {
public:
    RtlBoard() : top_(std::make_unique<Vmarket_maker_top>()) {
        top_->reset = 0;  // Bambu's reset is active low
        top_->start_port = 0;
        for (int i = 0; i < 4; ++i) {
            Tick();
        }
        top_->reset = 1;
        Tick();
    }

    // Same arguments as market_maker_top; returns the cycles from start to
    // done.
    std::uint64_t Call(unsigned char kind, const unsigned char message[64], unsigned char size,
                       unsigned long long now, long long credit, bool halt,
                       unsigned char orders[4][64], unsigned char order_sizes[4],
                       unsigned char* order_count, bool* book_valid, long long* bid_price,
                       long long* ask_price, long long* position, long long* cash) {
        std::memcpy(memory_ + kMessage, message, 64);
        std::memset(memory_ + kOrders, 0, kMemorySize - kOrders);

        top_->kind = kind;
        top_->message = kBase + kMessage;
        top_->size = size;
        top_->now = now;
        top_->credit = static_cast<std::uint64_t>(credit);
        top_->halt = halt;
        top_->orders = kBase + kOrders;
        top_->order_sizes = kBase + kOrderSizes;
        top_->order_count = kBase + kOrderCount;
        top_->book_valid = kBase + kBookValid;
        top_->bid_price = kBase + kBidPrice;
        top_->ask_price = kBase + kAskPrice;
        top_->position = kBase + kPosition;
        top_->cash = kBase + kCash;

        // One idle cycle first: a start pulse in the cycle the block still
        // shows done from the previous call is missed.
        Tick();
        top_->start_port = 1;
        std::uint64_t cycles = 0;
        do {
            Tick();
            top_->start_port = 0;
            if (++cycles > kMaxCycles) {
                throw std::runtime_error("RtlBoard: the block didn't finish within 10 million cycles");
            }
        } while (!top_->done_port);

        std::memcpy(orders, memory_ + kOrders, 4 * 64);
        std::memcpy(order_sizes, memory_ + kOrderSizes, 4);
        *order_count = memory_[kOrderCount];
        *book_valid = memory_[kBookValid] != 0;
        *bid_price = ReadInt64(kBidPrice);
        *ask_price = ReadInt64(kAskPrice);
        *position = ReadInt64(kPosition);
        *cash = ReadInt64(kCash);
        return cycles;
    }

private:
    static constexpr std::uint32_t kBase = 0x40000000;
    static constexpr std::uint32_t kMessage = 0x000;      // 64 bytes
    static constexpr std::uint32_t kOrders = 0x040;       // 4 x 64 bytes
    static constexpr std::uint32_t kOrderSizes = 0x140;   // 4 bytes
    static constexpr std::uint32_t kOrderCount = 0x144;   // 1 byte
    static constexpr std::uint32_t kBookValid = 0x148;    // 1 byte
    static constexpr std::uint32_t kBidPrice = 0x150;     // 8 bytes each, little-endian
    static constexpr std::uint32_t kAskPrice = 0x158;
    static constexpr std::uint32_t kPosition = 0x160;
    static constexpr std::uint32_t kCash = 0x168;
    static constexpr std::uint32_t kMemorySize = 0x200;
    static constexpr std::uint64_t kMaxCycles = 10000000;

    // Per channel: a 32-bit address, 64-bit data, and a 7-bit access size
    // (in bits). The number of channels follows from the address port's
    // width, which depends on the Bambu options used.
    static constexpr int kAddressBits = 32;
    static constexpr int kDataBits = 64;
    static constexpr int kSizeBits = 7;
    static constexpr int kChannels =
        static_cast<int>(sizeof(Vmarket_maker_top::Mout_addr_ram) * 8 / kAddressBits);

    // A reply due on the next cycle: M_DataRdy for the channel, and the data
    // for a read.
    struct Reply {
        int channel;
        bool read;
        std::uint64_t data;
    };

    // One clock cycle. The replies to last cycle's requests are presented
    // first; then the block's requests for this cycle are served; then the
    // clock rises.
    void Tick() {
        for (int channel = 0; channel < kChannels; ++channel) {
            rtl_bits::Set(top_->M_DataRdy, channel, 1, 0);
            rtl_bits::Set(top_->M_Rdata_ram, kDataBits * channel, kDataBits, 0);
        }
        for (const Reply& reply : replies_) {
            rtl_bits::Set(top_->M_DataRdy, reply.channel, 1, 1);
            if (reply.read) {
                rtl_bits::Set(top_->M_Rdata_ram, kDataBits * reply.channel, kDataBits, reply.data);
            }
        }
        replies_.clear();

        top_->clock = 0;
        top_->eval();
        for (int channel = 0; channel < kChannels; ++channel) {
            Serve(channel);
        }
        top_->clock = 1;
        top_->eval();
    }

    void Serve(int channel) {
        const bool read = rtl_bits::Get(top_->Mout_oe_ram, channel, 1);
        const bool write = rtl_bits::Get(top_->Mout_we_ram, channel, 1);
        if (!read && !write) {
            return;
        }
        const auto bus_address =
            static_cast<std::uint32_t>(rtl_bits::Get(top_->Mout_addr_ram, kAddressBits * channel, kAddressBits));
        if (bus_address < kBase) {
            return;  // an internal memory's address: it answers itself
        }
        const std::uint32_t address = bus_address - kBase;
        const auto bytes = static_cast<unsigned>(
            rtl_bits::Get(top_->Mout_data_ram_size, kSizeBits * channel, kSizeBits) / 8);
        if (address + bytes > kMemorySize) {
            throw std::runtime_error("RtlBoard: the block accessed memory outside its arguments");
        }
        std::uint64_t data = 0;
        if (write) {
            data = rtl_bits::Get(top_->Mout_Wdata_ram, kDataBits * channel, kDataBits);
            for (unsigned b = 0; b < bytes; ++b) {
                memory_[address + b] = static_cast<unsigned char>(data >> (8 * b));
            }
        } else {
            for (unsigned b = 0; b < bytes; ++b) {
                data |= std::uint64_t{memory_[address + b]} << (8 * b);
            }
        }
        replies_.push_back({channel, read, data});
    }

    long long ReadInt64(std::uint32_t address) const {
        std::uint64_t value = 0;
        for (int b = 0; b < 8; ++b) {
            value |= std::uint64_t{memory_[address + b]} << (8 * b);
        }
        return static_cast<long long>(value);
    }

    std::unique_ptr<Vmarket_maker_top> top_;
    unsigned char memory_[kMemorySize] = {};
    std::vector<Reply> replies_;
};
