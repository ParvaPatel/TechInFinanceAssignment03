// This file was generated with the help of Claude Code.
//
// The software cold path: code that runs on the CPU next to the FPGA, not in
// hardware. Like assignment 2's cold path, it runs on each timer tick: it
// reads the chip's state (Status) and writes its results back (Control).
// The testbench calls OnTimer (testbench/main.cpp) and passes the result to
// the hardware with the timer event (design/top.h: credit, halt).
//
// This is ordinary C++20, compiled with the testbench and never by the HLS
// tool: doubles, std::log, std::sqrt, and the standard library are all fine
// here. It can include the simulator's headers (sim/...), but not the
// design's (design/...): copy what you need.
//
// As handed out, the hardware runs the cold path itself (the design's
// MarketMaker::OnTimer) and ignores Control, so this does nothing. Moving
// the cold path here is up to you.
#pragma once

#include <cstdint>

namespace software {

// The chip's state after its latest event (design/top.h's outputs).
struct Status {
    bool book_valid = false;  // both sides present and not crossed
    std::int64_t bid_price = 0;
    std::int64_t ask_price = 0;
    std::int64_t position = 0;  // shares, positive = long
    std::int64_t cash = 0;      // price units x shares
};

// What the cold path tells the chip, with each timer event.
struct Control {
    std::int64_t credit = 0;  // half-spread to quote with, in price units
    bool halt = false;        // cancel everything and stop quoting
};

class ColdPath {
public:
    // Called on every timer tick, with the chip's state after its latest
    // event (nothing has changed since).
    Control OnTimer(const Status& latest);
};

}  // namespace software
