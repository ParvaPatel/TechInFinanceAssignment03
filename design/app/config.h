// This file was generated with the help of Claude Code.
//
// Strategy and risk parameters. These are part of the fixed behavior: changing
// any of them changes the order stream, and `make verify` will fail.
#pragma once

#include <cstdint>

#include "sim/messages/types.h"

namespace app {

// Size of each quote, in shares.
constexpr std::uint32_t kQuoteShares = 100;

// Minimum half-spread, in Price units ($0.01).
constexpr sim::Price kMinCredit = 100;

// Half-spread multiplier on volatility: credit = kCreditK * vol * mid.
constexpr double kCreditK = 2.0;

// Maximum absolute position, in shares.
constexpr std::int64_t kPositionLimit = 500;

// Maximum loss before quoting stops, in Price units x shares ($100).
constexpr std::int64_t kLossLimit = 1'000'000;

// (HLS port: the tables below become the chip's RAM. At assignment 1's sizes
// ($2,000 and 1 << 20) they need about 19 MB; the ECP5 has about 470 KB.
// Prices and refs outside these limits are not checked: the range checks
// threw exceptions.)

// The price ladder covers prices from $0 up to (not including) this.
constexpr sim::Price kMaxPrice = 110 * sim::kPriceScale;  // (HLS port: was $2,000)

// Capacity of the order table, indexed by exchange order ref.
constexpr std::uint64_t kMaxOrderRefs = 1 << 10;  // (HLS port: was 1 << 20)

}  // namespace app
