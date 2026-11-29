// This file was generated with the help of Claude Code.
//
// HLS top level: assignment 1's MarketMaker as one hardware function.
//
// Each call handles one event (a market data message, an execution report,
// or a timer tick) and returns the orders it produced. The market maker's
// state lives in static objects, so it persists from one call to the next
// (in hardware: registers and RAMs inside the block).
#include "top.h"

#include <cstdint>

#include "app/market_maker.h"

void market_maker_top(unsigned char kind, const unsigned char message[64], unsigned char size,
                      unsigned long long now, long long credit, bool halt,
                      unsigned char orders[4][64], unsigned char order_sizes[4],
                      unsigned char* order_count, bool* book_valid, long long* bid_price,
                      long long* ask_price, long long* position, long long* cash) {
    static app::DecisionLog decisions;
    static app::LatencyLog latency;
    static sim::OrderEntrySession session;
    static app::MarketMaker market_maker(session, decisions, latency);

    // The message as 64-bit words (none for a timer): each read from
    // `message` is a memory access, and the bus carries 64 bits, so 8 reads
    // instead of a byte at a time. All 8, in a fully unrolled loop, so that
    // every index is a constant and `words` can be registers, not a RAM.
    // (`Word` may alias the bytes, so reading them through it is allowed.)
    typedef std::uint64_t __attribute__((may_alias)) Word;
    const Word* message_words = reinterpret_cast<const Word*>(message);
    std::uint64_t words[8] = {};
    if (kind != kEventTimer) {
#pragma unroll
        for (int w = 0; w < 8; ++w) {
            words[w] = message_words[w];
        }
    }
    session.now = now;
    session.sent_count = 0;

    const sim::Bytes view(words, size);
    if (kind == kEventMarketData) {
        market_maker.OnMarketData(view);
    } else if (kind == kEventExecutionReport) {
        market_maker.OnExecutionReport(view);
    } else {
        market_maker.OnTimer(now, credit, halt);
    }

    // Only the orders sent, and only the words holding their bytes: the
    // testbench reads nothing else (top.h). Each write to `orders` is a
    // memory access, and the bus carries 64 bits, so a word at a time.
    Word* order_words = reinterpret_cast<Word*>(&orders[0][0]);
    for (int i = 0; i < session.sent_count; ++i) {
        // Fully unrolled: at most 4 words (the largest order, a Replace, is
        // 29 bytes), so every index is a constant.
#pragma unroll
        for (int w = 0; w < 4; ++w) {
            if (w < (session.sent[i].size + 7) / 8) {
                order_words[8 * i + w] = session.sent[i].words[w];
            }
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
