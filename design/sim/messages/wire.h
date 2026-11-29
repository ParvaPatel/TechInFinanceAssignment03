// This file was generated with the help of Claude Code.
//
// A Packet is the unit of transfer between the exchange and a participant.
// Every message is a packed, fixed-layout struct (little-endian on the wire).
//
// HLS port of assignment 1's wire.h. Assignment 1 copied whole structs to and
// from bytes with memcpy and passed bytes around as C++20 std::span. HLS
// tools compile a subset of C++ (C++14 here), and handle a memcpy between
// bytes and a packed struct poorly (some reject it outright), so:
//   - Bytes stands in for std::span<const std::byte>;
//   - Encode and Decode are declared here and specialized per message in
//     wire_fields.h, which reads and writes each field at its byte offset.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace sim {

constexpr std::size_t kMaxPacketSize = 64;

// A read-only view of a message (the parts of std::span that the app uses),
// held as little-endian 64-bit words: byte i is bits 8*(i%8) to 8*(i%8)+7 of
// words[i/8]. (Was a byte pointer. In hardware the message arrives over a
// 64-bit bus, and reading it a word per access takes 8 times fewer accesses
// than a byte per access.)
class Bytes {
public:
    Bytes(const std::uint64_t* words, std::size_t size) : words_(words), size_(size) {}

    const std::uint64_t* data() const { return words_; }
    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    Bytes first(std::size_t count) const { return Bytes(words_, count); }
    std::uint8_t operator[](std::size_t i) const {
        return static_cast<std::uint8_t>(words_[i / 8] >> (8 * (i % 8)));
    }

private:
    const std::uint64_t* words_;
    std::size_t size_;
};

struct Packet {
    std::uint8_t size = 0;
    // The message's bytes as little-endian 64-bit words, as in Bytes. (Was a
    // byte array; the orders go out over the 64-bit bus a word at a time.)
    std::uint64_t words[kMaxPacketSize / 8] = {};
};

// Serializes a message (specialized per message type in wire_fields.h).
template <typename Msg>
Packet Encode(const Msg& msg);

// Reads a message from its bytes (specialized per message type in
// wire_fields.h). Assignment 1 threw if the size didn't match; HLS has no
// exceptions, so the size isn't checked.
template <typename Msg>
Msg Decode(Bytes bytes);

// The first byte of every message identifies its type.
inline char MessageTypeOf(Bytes bytes) {
    return bytes.empty() ? '\0' : static_cast<char>(bytes[0]);
}

}  // namespace sim
