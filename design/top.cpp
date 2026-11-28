// This file was generated with the help of Claude Code.
//
// HLS top level: assignment 1's MarketMaker as one hardware function.
//
// Each call handles one event (a market data message, an execution report,
// or a timer tick) and returns the orders it produced. The market maker's
// state lives in static objects, so it persists from one call to the next
// (in hardware: registers and RAMs inside the block).
#include "top.h"

#include "app/market_maker.h"

void market_maker_top(unsigned char kind, const unsigned char message[64], unsigned char size,
                      unsigned long long now, long long credit, bool halt,
                      unsigned char orders[4][64], unsigned char order_sizes[4],
                      unsigned char* order_count, bool* book_valid, long long* bid_price,
                      long long* ask_price, long long* position, long long* cash) {
    // The cold path (volatility, credit, loss limit) still runs here, in
    // hardware (MarketMaker::OnTimer), so the software cold path's results
    // aren't used.
    (void)credit;
    (void)halt;
    static app::DecisionLog decisions;
    static app::LatencyLog latency;
    static sim::OrderEntrySession session;
    static app::MarketMaker market_maker(session, decisions, latency);

    unsigned char bytes[64];
    for (int i = 0; i < 64; ++i) {
        bytes[i] = message[i];
    }
    session.now = now;
    session.sent_count = 0;

    const sim::Bytes view(bytes, size);
    if (kind == kEventMarketData) {
        market_maker.OnMarketData(view);
    } else if (kind == kEventExecutionReport) {
        market_maker.OnExecutionReport(view);
    } else {
        market_maker.OnTimer(now);
    }

    for (int i = 0; i < sim::kMaxOrdersPerEvent; ++i) {
        for (int j = 0; j < 64; ++j) {
            orders[i][j] = session.sent[i].data[j];
        }
        order_sizes[i] = session.sent[i].size;
    }
    *order_count = static_cast<unsigned char>(session.sent_count);

    // State for the software cold path.
    const app::BookTop& top = market_maker.top();
    *book_valid = top.Valid();
    *bid_price = top.bid_price;
    *ask_price = top.ask_price;
    *position = market_maker.orders().position();
    *cash = market_maker.orders().cash();
}
