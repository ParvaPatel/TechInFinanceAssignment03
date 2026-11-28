// This file was generated with the help of Claude Code.

#include "app/market_maker.h"

#include "sim/messages/execution_report.h"
#include "sim/messages/market_data.h"
#include "sim/messages/wire.h"

namespace app {

namespace md = sim::md;
namespace oe = sim::oe;

void MarketMaker::OnMarketData(sim::Bytes bytes) {
    const auto header = sim::Decode<md::Header>(bytes.first(sizeof(md::Header)));
    if (header.sequence != next_sequence_) {
        risk_.LatchSequenceGap();
    }
    next_sequence_ = header.sequence + 1;

    switch (header.type) {
        case md::MsgType::AddOrder:
            book_.Apply(sim::Decode<md::AddOrder>(bytes));
            break;
        case md::MsgType::OrderExecuted:
            book_.Apply(sim::Decode<md::OrderExecuted>(bytes));
            break;
        case md::MsgType::OrderCancel:
            book_.Apply(sim::Decode<md::OrderCancel>(bytes));
            break;
        case md::MsgType::OrderDelete:
            book_.Apply(sim::Decode<md::OrderDelete>(bytes));
            break;
        case md::MsgType::OrderReplace:
            book_.Apply(sim::Decode<md::OrderReplace>(bytes));
            break;
    }

    Requote();
    latency_.Record(sim::DeliveryKind::MarketData, header.sequence);
}

void MarketMaker::OnExecutionReport(sim::Bytes bytes) {
    const auto header = sim::Decode<oe::ReportHeader>(bytes.first(sizeof(oe::ReportHeader)));
    switch (header.type) {
        case oe::OutboundType::Accepted: {
            const auto msg = sim::Decode<oe::Accepted>(bytes);
            orders_.OnAccepted(msg);
            book_.MarkOwn(msg.order_ref);
            break;
        }
        case oe::OutboundType::Replaced: {
            const auto msg = sim::Decode<oe::Replaced>(bytes);
            orders_.OnReplaced(msg);
            book_.MarkOwn(msg.order_ref);
            break;
        }
        case oe::OutboundType::Executed:
            orders_.OnExecuted(sim::Decode<oe::Executed>(bytes));
            break;
        case oe::OutboundType::Rejected:
            orders_.OnRejected(sim::Decode<oe::Rejected>(bytes));
            break;
        case oe::OutboundType::Canceled:
            orders_.OnCanceled(sim::Decode<oe::Canceled>(bytes));
            break;
    }

    Requote();
    latency_.Record(sim::DeliveryKind::ExecutionReport, header.sequence);
}

void MarketMaker::Requote() {
    // (HLS port: return codes instead of exceptions; same decisions.)
    if (const char* reason = risk_.StandingViolation()) {
        if (!halted_) {
            Halt(reason);
        }
        return;
    }
    const BookTop top = book_.top();
    if (RiskGate::BookInvalid(top)) {
        // BookInvalid: skip this tick; resting quotes stay.
        return;
    }

    const sim::Price fair_value = CalcMicroprice(top);
    // The credit from the latest timer tick (the latest volatility estimate).
    QuoteSide(sim::Side::Buy, RoundToTick(fair_value - credit_, sim::Side::Buy));
    QuoteSide(sim::Side::Sell, RoundToTick(fair_value + credit_, sim::Side::Sell));
}

void MarketMaker::QuoteSide(sim::Side side, sim::Price desired) {
    if (RiskGate::PositionBreached(side, orders_.position())) {
        // This side is blocked; the other side still quotes.
        return;
    }

    const Quote& q = orders_.quote(side);
    if (q.pending || (q.live && q.price == desired)) {
        return;
    }
    orders_.SendQuote(side, desired, kQuoteShares);
}

// The cold path ran in software just before this (software/cold_path.cpp):
// `credit` and `halt` are its results.
void MarketMaker::OnTimer(sim::Timestamp now, sim::Price credit, bool halt) {
    credit_ = credit;
    if (halt) {
        risk_.LatchLossLimit();
    }
    if (risk_.Halted() && !halted_) {
        Halt("loss limit breached");
    }

    Reconcile(now);
    latency_.Record(sim::DeliveryKind::Timer, now);
}

// Checks every quote sent since the last timer: on the tick grid, standard
// size, positive price.
void MarketMaker::Reconcile(sim::Timestamp now) {
    const auto& history = orders_.history();
    for (; reconciled_ < history.size(); ++reconciled_) {
        const QuoteRecord& r = history[reconciled_];
        if (r.price <= 0 || r.price % sim::kTickSize != 0 || r.shares != kQuoteShares) {
            decisions_.Note(now, "RECONCILE mismatch");
        }
    }
}

void MarketMaker::Halt(const char* reason) {
    halted_ = true;
    decisions_.Note(session_.Now(), reason);
    orders_.CancelAll();
}

}  // namespace app
