// This file was generated with the help of Claude Code.
//
// Field-by-field Encode/Decode (HLS port; new file). Assignment 1's wire.h
// memcpys whole packed structs, which HLS tools handle poorly (some reject
// it outright). These read and write each field at its byte offset,
// little-endian, with the same results.
#pragma once

#include <cstdint>

#include "sim/messages/execution_report.h"
#include "sim/messages/market_data.h"
#include "sim/messages/order_entry.h"
#include "sim/messages/wire.h"

namespace sim {

// Reads the field of type T at byte `offset` of a message held as
// little-endian 64-bit words (see Bytes in wire.h). A field may straddle two
// words. With the offsets constant, as they all are, this is only wiring: no
// memory access per byte.
template <typename T>
T Load(const std::uint64_t* words, int offset) {
    const int word = offset / 8;
    const int shift = 8 * (offset % 8);
    std::uint64_t value = words[word] >> shift;
    if (shift + 8 * static_cast<int>(sizeof(T)) > 64) {
        value |= words[word + 1] << (64 - shift);
    }
    if (sizeof(T) < 8) {
        value &= (std::uint64_t{1} << (8 * sizeof(T))) - 1;  // the field's own bytes only
    }
    return static_cast<T>(value);
}

// Writes `field` at byte `offset` of a message held as little-endian 64-bit
// words that start zeroed (see Packet in wire.h). The mirror of Load: with a
// constant offset, only wiring.
template <typename T>
void Store(std::uint64_t* words, int offset, T field) {
    auto value = static_cast<std::uint64_t>(field);
    if (sizeof(T) < 8) {
        value &= (std::uint64_t{1} << (8 * sizeof(T))) - 1;  // the field's own bytes only
    }
    const int word = offset / 8;
    const int shift = 8 * (offset % 8);
    words[word] |= value << shift;
    if (shift + 8 * static_cast<int>(sizeof(T)) > 64) {
        words[word + 1] |= value >> (64 - shift);
    }
}

// ---- Market data ----

template <>
inline md::Header Decode<md::Header>(Bytes s) {
    const std::uint64_t* b = s.data();
    md::Header m;
    m.type = Load<md::MsgType>(b, 0);
    m.instrument = Load<InstrumentId>(b, 1);
    m.sequence = Load<std::uint64_t>(b, 3);
    m.timestamp = Load<Timestamp>(b, 11);
    return m;
}

template <>
inline md::AddOrder Decode<md::AddOrder>(Bytes s) {
    const std::uint64_t* b = s.data();
    md::AddOrder m;
    m.header = Decode<md::Header>(s);
    m.order_ref = Load<OrderRef>(b, 19);
    m.side = Load<Side>(b, 27);
    m.shares = Load<std::uint32_t>(b, 28);
    m.price = Load<Price>(b, 32);
    return m;
}

template <>
inline md::OrderExecuted Decode<md::OrderExecuted>(Bytes s) {
    const std::uint64_t* b = s.data();
    md::OrderExecuted m;
    m.header = Decode<md::Header>(s);
    m.order_ref = Load<OrderRef>(b, 19);
    m.executed_shares = Load<std::uint32_t>(b, 27);
    m.match_number = Load<std::uint64_t>(b, 31);
    return m;
}

template <>
inline md::OrderCancel Decode<md::OrderCancel>(Bytes s) {
    const std::uint64_t* b = s.data();
    md::OrderCancel m;
    m.header = Decode<md::Header>(s);
    m.order_ref = Load<OrderRef>(b, 19);
    m.canceled_shares = Load<std::uint32_t>(b, 27);
    return m;
}

template <>
inline md::OrderDelete Decode<md::OrderDelete>(Bytes s) {
    const std::uint64_t* b = s.data();
    md::OrderDelete m;
    m.header = Decode<md::Header>(s);
    m.order_ref = Load<OrderRef>(b, 19);
    return m;
}

template <>
inline md::OrderReplace Decode<md::OrderReplace>(Bytes s) {
    const std::uint64_t* b = s.data();
    md::OrderReplace m;
    m.header = Decode<md::Header>(s);
    m.original_order_ref = Load<OrderRef>(b, 19);
    m.new_order_ref = Load<OrderRef>(b, 27);
    m.shares = Load<std::uint32_t>(b, 35);
    m.price = Load<Price>(b, 39);
    return m;
}

// ---- Execution reports ----

template <>
inline oe::ReportHeader Decode<oe::ReportHeader>(Bytes s) {
    const std::uint64_t* b = s.data();
    oe::ReportHeader m;
    m.type = Load<oe::OutboundType>(b, 0);
    m.sequence = Load<std::uint64_t>(b, 1);
    m.timestamp = Load<Timestamp>(b, 9);
    return m;
}

template <>
inline oe::Accepted Decode<oe::Accepted>(Bytes s) {
    const std::uint64_t* b = s.data();
    oe::Accepted m;
    m.header = Decode<oe::ReportHeader>(s);
    m.token = Load<Token>(b, 17);
    m.side = Load<Side>(b, 25);
    m.shares = Load<std::uint32_t>(b, 26);
    m.instrument = Load<InstrumentId>(b, 30);
    m.price = Load<Price>(b, 32);
    m.time_in_force = Load<oe::TimeInForce>(b, 40);
    m.order_ref = Load<OrderRef>(b, 41);
    return m;
}

template <>
inline oe::Replaced Decode<oe::Replaced>(Bytes s) {
    const std::uint64_t* b = s.data();
    oe::Replaced m;
    m.header = Decode<oe::ReportHeader>(s);
    m.replacement_token = Load<Token>(b, 17);
    m.previous_token = Load<Token>(b, 25);
    m.side = Load<Side>(b, 33);
    m.shares = Load<std::uint32_t>(b, 34);
    m.price = Load<Price>(b, 38);
    m.order_ref = Load<OrderRef>(b, 46);
    return m;
}

template <>
inline oe::Executed Decode<oe::Executed>(Bytes s) {
    const std::uint64_t* b = s.data();
    oe::Executed m;
    m.header = Decode<oe::ReportHeader>(s);
    m.token = Load<Token>(b, 17);
    m.executed_shares = Load<std::uint32_t>(b, 25);
    m.price = Load<Price>(b, 29);
    m.match_number = Load<std::uint64_t>(b, 37);
    m.liquidity = Load<oe::Liquidity>(b, 45);
    return m;
}

template <>
inline oe::Rejected Decode<oe::Rejected>(Bytes s) {
    const std::uint64_t* b = s.data();
    oe::Rejected m;
    m.header = Decode<oe::ReportHeader>(s);
    m.token = Load<Token>(b, 17);
    m.reason = Load<oe::RejectReason>(b, 25);
    return m;
}

template <>
inline oe::Canceled Decode<oe::Canceled>(Bytes s) {
    const std::uint64_t* b = s.data();
    oe::Canceled m;
    m.header = Decode<oe::ReportHeader>(s);
    m.token = Load<Token>(b, 17);
    m.decrement_shares = Load<std::uint32_t>(b, 25);
    m.reason = Load<oe::CancelReason>(b, 29);
    return m;
}

// ---- Order entry ----

template <>
inline Packet Encode<oe::EnterOrder>(const oe::EnterOrder& m) {
    Packet p;
    std::uint64_t* b = p.words;
    p.size = 25;
    Store(b, 0, m.type);
    Store(b, 1, m.token);
    Store(b, 9, m.side);
    Store(b, 10, m.shares);
    Store(b, 14, m.instrument);
    Store(b, 16, m.price);
    Store(b, 24, m.time_in_force);
    return p;
}

template <>
inline Packet Encode<oe::ReplaceOrder>(const oe::ReplaceOrder& m) {
    Packet p;
    std::uint64_t* b = p.words;
    p.size = 29;
    Store(b, 0, m.type);
    Store(b, 1, m.existing_token);
    Store(b, 9, m.replacement_token);
    Store(b, 17, m.shares);
    Store(b, 21, m.price);
    return p;
}

template <>
inline Packet Encode<oe::CancelOrder>(const oe::CancelOrder& m) {
    Packet p;
    std::uint64_t* b = p.words;
    p.size = 13;
    Store(b, 0, m.type);
    Store(b, 1, m.token);
    Store(b, 9, m.shares);
    return p;
}

}  // namespace sim
