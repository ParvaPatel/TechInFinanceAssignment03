// This file was generated with the help of Claude Code.
//
// Pre-trade risk checks.
//
// (HLS port: assignment 1's version throws RiskViolation; hardware has no
// exceptions, so each check returns whether it failed instead. Same rules.)
#pragma once

#include <cstdint>

#include "app/config.h"
#include "app/strategy/pricing.h"

namespace app {

class RiskGate {
public:
    void LatchSequenceGap() { sequence_gap_ = true; }
    void LatchLossLimit() { loss_limit_breached_ = true; }
    bool Halted() const { return sequence_gap_ || loss_limit_breached_; }

    // Standing conditions: once latched, nothing is quoted for the rest of the run.
    const char* StandingViolation() const {
        if (sequence_gap_) {
            return "market data sequence gap";
        }
        if (loss_limit_breached_) {
            return "loss limit breached";
        }
        return nullptr;
    }

    // Also guards the division in CalcMicroprice.
    static bool BookInvalid(const BookTop& top) { return !top.Valid(); }

    // A new or replacement quote of kQuoteShares on `side` must not be able to
    // take the position past the limit.
    static bool PositionBreached(sim::Side side, std::int64_t position) {
        return side == sim::Side::Buy ? position + kQuoteShares > kPositionLimit
                                      : position - kQuoteShares < -kPositionLimit;
    }

private:
    bool sequence_gap_ = false;
    bool loss_limit_breached_ = false;
};

}  // namespace app
