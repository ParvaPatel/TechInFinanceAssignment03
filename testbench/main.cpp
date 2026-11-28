// This file was generated with the help of Claude Code.
//
// Testbench: runs your design inside assignment 1's simulator and writes the
// orders it sent (orders.txt, the same format as assignment 1), so `make
// verify` can compare them with assignment 1's expected orders.
//
// Built two ways (see the Makefile):
//   - testbench:      calls market_maker_top as ordinary C++ (`make verify`);
//   - testbench_rtl:  runs the Verilog that Bambu generated from it, under
//                     Verilator (`make verify-rtl`), and also writes
//                     latency.txt: the cycles each event took in hardware.
//
// The design is compiled separately with its namespaces renamed (sim ->
// hls_sim, app -> hls_app), so its copies of the message types don't clash
// with the simulator's. The two sides only share top.h, which uses plain C
// types.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <string>

#include "sim/messages/format.h"
#include "sim/messages/order_entry.h"
#include "sim/messages/wire.h"
#include "sim/runtime/capture.h"
#include "sim/runtime/simulator.h"
#include "software/cold_path.h"
#include "top.h"

#ifdef MARKET_MAKER_RTL
#include "rtl_board.h"
#endif

namespace {

// Cycles per event, for one kind of event.
struct LatencyStats {
    std::uint64_t count = 0;
    std::uint64_t total = 0;
    std::uint64_t max = 0;

    void Add(std::uint64_t cycles) {
        ++count;
        total += cycles;
        max = std::max(max, cycles);
    }
};

// Sends one order the design produced (its wire bytes) on the session.
void SendOrder(sim::OrderEntrySession& session, const unsigned char* data, unsigned char size) {
    const std::span<const std::byte> order(reinterpret_cast<const std::byte*>(data), size);
    switch (static_cast<sim::oe::InboundType>(sim::MessageTypeOf(order))) {
        case sim::oe::InboundType::EnterOrder:
            session.Send(sim::Decode<sim::oe::EnterOrder>(order));
            break;
        case sim::oe::InboundType::ReplaceOrder:
            session.Send(sim::Decode<sim::oe::ReplaceOrder>(order));
            break;
        case sim::oe::InboundType::CancelOrder:
            session.Send(sim::Decode<sim::oe::CancelOrder>(order));
            break;
    }
}

// The simulator Application: forwards every event to the design and sends
// the orders it returns.
class Design {
public:
    explicit Design(sim::OrderEntrySession& session) : session_(session) {}

    void OnMarketData(std::span<const std::byte> bytes) {
        Call(kEventMarketData, bytes, session_.Now(), {}, market_data_);
    }
    void OnExecutionReport(std::span<const std::byte> bytes) {
        Call(kEventExecutionReport, bytes, session_.Now(), {}, reports_);
    }
    // The cold path runs here, on the CPU (software/cold_path.h), with the
    // chip's state after its latest event; its results go to the chip with
    // the timer event, as assignment 2 wrote its credit and halt registers.
    void OnTimer(sim::Timestamp now) {
        const software::Control control = cold_path_.OnTimer(status_);
        Call(kEventTimer, {}, now, control, timers_);
    }

    void WriteLatency(std::ostream& out) const {
        out << "first event (includes start-up): " << first_event_cycles_ << " cycles\n";
        const std::pair<const char*, const LatencyStats*> kinds[] = {
            {"market data", &market_data_}, {"execution report", &reports_}, {"timer", &timers_}};
        for (const auto& [name, stats] : kinds) {
            if (stats->count > 0) {
                out << name << ": " << stats->count << " events, mean "
                    << stats->total / stats->count << " cycles, max " << stats->max << " cycles\n";
            }
        }
    }

private:
    void Call(unsigned char kind, std::span<const std::byte> bytes, sim::Timestamp now,
              const software::Control& control, LatencyStats& stats) {
        unsigned char message[64] = {};
        std::memcpy(message, bytes.data(), std::min<std::size_t>(bytes.size(), 64));
        unsigned char orders[4][64] = {};
        unsigned char order_sizes[4] = {};
        unsigned char order_count = 0;
        const auto size = static_cast<unsigned char>(bytes.size());
        bool book_valid = false;
        long long bid_price = 0;
        long long ask_price = 0;
        long long position = 0;
        long long cash = 0;
#ifdef MARKET_MAKER_RTL
        const std::uint64_t cycles = board_.Call(
            kind, message, size, now, control.credit, control.halt, orders, order_sizes,
            &order_count, &book_valid, &bid_price, &ask_price, &position, &cash);
        // The first event also runs the start-up (constructors of the
        // design's static objects), so it is reported on its own.
        if (first_event_) {
            first_event_cycles_ = cycles;
            first_event_ = false;
        } else {
            stats.Add(cycles);
        }
#else
        market_maker_top(kind, message, size, now, control.credit, control.halt, orders,
                         order_sizes, &order_count, &book_valid, &bid_price, &ask_price,
                         &position, &cash);
        (void)stats;
#endif
        status_ = {book_valid, bid_price, ask_price, position, cash};
        for (int i = 0; i < std::min<int>(order_count, 4); ++i) {
            SendOrder(session_, orders[i], order_sizes[i]);
        }
    }

    sim::OrderEntrySession& session_;
    software::ColdPath cold_path_;
    software::Status status_;  // the chip's state after its latest event
#ifdef MARKET_MAKER_RTL
    RtlBoard board_;
#endif
    bool first_event_ = true;
    std::uint64_t first_event_cycles_ = 0;
    LatencyStats market_data_;
    LatencyStats reports_;
    LatencyStats timers_;
};

void WriteOrders(const sim::Capture& capture, std::ostream& out) {
    for (const sim::SendRecord& s : capture.sends) {
        out << capture.deliveries[s.delivery_index].sim_time << ' '
            << sim::FormatInbound(s.packet.view()) << '\n';
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: " << argv[0] << " <scenario.scn> <out dir>\n";
        return 2;
    }
    try {
        const std::filesystem::path out_dir = argv[2];
        std::filesystem::create_directories(out_dir);

        sim::Simulator simulator(sim::LoadScenario(argv[1]));
        sim::Capture capture;
        simulator.set_capture(&capture);
        Design design(simulator.session());
        simulator.Run(design);

        std::ofstream orders(out_dir / "orders.txt");
        WriteOrders(capture, orders);
#ifdef MARKET_MAKER_RTL
        std::ofstream latency(out_dir / "latency.txt");
        design.WriteLatency(latency);
#endif
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
