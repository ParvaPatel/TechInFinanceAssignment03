// This file was generated with the help of Claude Code.
//
// Fair value and quote prices: the pricing half of the strategy. (The
// volatility and the credit are computed in software: software/cold_path.cpp.)
#pragma once

#include <cstdint>

#include "app/config.h"
#include "sim/messages/types.h"

namespace app {

// Best bid and ask of the market, excluding our own orders. A size of 0 means
// that side of the book is empty.
struct BookTop {
    sim::Price bid_price = 0;
    sim::Price ask_price = 0;
    // (Narrowed from 64 bits: a level holds at most kMaxOrderRefs orders of
    // at most sim::kMaxOrderShares shares each, about 1.0e9, below 2^32.)
    std::uint32_t bid_size = 0;
    std::uint32_t ask_size = 0;

    bool Valid() const { return bid_size > 0 && ask_size > 0 && bid_price < ask_price; }
};

// floor(dividend / divisor), for a quotient known to be below 2^21.
//
// Restoring division, one quotient bit per step, from the top: subtract the
// divisor shifted to that bit if it fits. No multipliers, unlike the generic
// 64-bit division (Bambu builds that from 28 of them, Newton-Raphson). Exact
// whenever the quotient is below 2^21, i.e. dividend < divisor * 2^21.
// Divisors here are below 2^33, so divisor << 20 still fits in 64 bits.
inline std::uint32_t DivideBelow2To21(std::uint64_t dividend, std::uint64_t divisor) {
    std::uint64_t remainder = dividend;
    std::uint32_t quotient = 0;
    for (int bit = 20; bit >= 0; --bit) {
        const std::uint64_t shifted = divisor << bit;
        if (remainder >= shifted) {
            remainder -= shifted;
            quotient |= std::uint32_t{1} << bit;
        }
    }
    return quotient;
}

// Microprice: each side's price weighted by the *opposite* side's size, so the
// fair value leans toward the side more likely to trade next.
//
// Integer arithmetic only, so the result is exact. The division floors to
// $0.0001. Precondition: top.Valid().
//
// (Narrowed: prices are positive and below kMaxPrice < 2^21, and sizes are
// below 2^32, so each product is below 2^53 and their sum below 2^54. Two
// unsigned 32 x 32-bit multiplies, exact in 64 bits, instead of 64 x 64.
// The quotient is a weighted average of the bid and the ask, so it lies
// between them, below kMaxPrice < 2^21: DivideBelow2To21 is exact.)
inline sim::Price CalcMicroprice(const BookTop& top) {
    const std::uint64_t total_size = std::uint64_t{top.bid_size} + top.ask_size;
    const std::uint64_t weighted =
        std::uint64_t{static_cast<std::uint32_t>(top.bid_price)} * top.ask_size +
        std::uint64_t{static_cast<std::uint32_t>(top.ask_price)} * top.bid_size;
    return static_cast<sim::Price>(DivideBelow2To21(weighted, total_size));
}

// Rounds a quote price to the tick grid, away from fair value: bids down,
// asks up, so rounding never narrows the spread.
//
// (Narrowed to 32 bits: a quote price is fair value, below kMaxPrice < 2^21,
// plus or minus the credit. Still signed, so it rounds exactly as before.)
inline sim::Price RoundToTick(sim::Price price, sim::Side side) {
    const auto p = static_cast<std::int32_t>(price);
    constexpr auto tick = static_cast<std::int32_t>(sim::kTickSize);
    if (side == sim::Side::Buy) {
        return p / tick * tick;
    }
    return (p + tick - 1) / tick * tick;
}

}  // namespace app
