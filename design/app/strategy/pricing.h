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
    std::uint64_t bid_size = 0;
    std::uint64_t ask_size = 0;

    bool Valid() const { return bid_size > 0 && ask_size > 0 && bid_price < ask_price; }
};

// Microprice: each side's price weighted by the *opposite* side's size, so the
// fair value leans toward the side more likely to trade next.
//
// Integer arithmetic only, so the result is exact. The division floors to
// $0.0001. Precondition: top.Valid().
inline sim::Price CalcMicroprice(const BookTop& top) {
    const auto total_size = static_cast<sim::Price>(top.bid_size + top.ask_size);
    return (top.bid_price * static_cast<sim::Price>(top.ask_size) +
            top.ask_price * static_cast<sim::Price>(top.bid_size)) /
           total_size;
}

// Rounds a quote price to the tick grid, away from fair value: bids down,
// asks up, so rounding never narrows the spread.
inline sim::Price RoundToTick(sim::Price price, sim::Side side) {
    if (side == sim::Side::Buy) {
        return price / sim::kTickSize * sim::kTickSize;
    }
    return (price + sim::kTickSize - 1) / sim::kTickSize * sim::kTickSize;
}

}  // namespace app
