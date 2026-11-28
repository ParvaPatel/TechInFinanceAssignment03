// This file was generated with the help of Claude Code.

#include "software/cold_path.h"

#include <algorithm>
#include <cmath>

namespace software {

namespace {

// Copied from design/app/config.h and design/app/strategy/pricing.h, which
// software/ can't include. They are part of the fixed behavior: changing any
// of them changes the orders.
constexpr std::int64_t kMinCredit = 100;        // minimum half-spread, price units ($0.01)
constexpr double kCreditK = 2.0;                // credit = kCreditK * vol * mid
constexpr std::int64_t kLossLimit = 1'000'000;  // price units x shares ($100)
constexpr double kLambda = 0.94;                // EWMA decay of the variance

}  // namespace

// Assignment 1's MarketMaker::OnTimer (sample the mid, update the volatility,
// check the loss limit), plus the credit, which assignment 1 computed in
// Requote on every message, from values that change only here.
Control ColdPath::OnTimer(const Status& latest) {
    if (latest.book_valid) {
        sampled_mid_ = (latest.bid_price + latest.ask_price) / 2;
        const double new_mid = static_cast<double>(sampled_mid_);
        if (last_mid_ > 0.0) {
            const double log_return = std::log(new_mid / last_mid_);
            ema_variance_ = kLambda * ema_variance_ + (1.0 - kLambda) * log_return * log_return;
        }
        last_mid_ = new_mid;
    }

    // Loss limit: marked to the sampled mid. Skipped until there is a mark.
    if (sampled_mid_ != 0) {
        const std::int64_t pnl = latest.cash + latest.position * sampled_mid_;
        if (pnl < -kLossLimit) {
            loss_limit_breached_ = true;
        }
    }

    // Half-spread in price units, rounded up (assignment 1's CalcCredit).
    const double credit = kCreditK * std::sqrt(ema_variance_) * static_cast<double>(sampled_mid_);
    return Control{std::max(kMinCredit, static_cast<std::int64_t>(std::ceil(credit))),
                   loss_limit_breached_};
}

}  // namespace software
