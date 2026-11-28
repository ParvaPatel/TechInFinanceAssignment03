// This file was generated with the help of Claude Code.
//
// The hardware function's interface. Plain C types only, so the software
// testbench can call it without seeing any of the design's own headers.
//
// This signature is the interface between your design and the testbench:
// don't change it. (extern "C" keeps the name plain, so the generated
// Verilog module is called market_maker_top.)
#pragma once

// Values of `kind`.
constexpr unsigned char kEventMarketData = 0;
constexpr unsigned char kEventExecutionReport = 1;
constexpr unsigned char kEventTimer = 2;

// Handles one event.
//
// Inputs:
//   kind      which event: market data, an execution report, or a timer tick.
//   message   the event's bytes; the first `size` are used (ignored for a
//             timer).
//   now       the simulated time, in nanoseconds.
//   credit,   from the software cold path (software/cold_path.h), on a timer
//   halt      tick: the half-spread to quote with (price units), and whether
//             to cancel everything and stop quoting. Zero on other events.
//             The CPU's way of writing to the chip, like assignment 2's
//             credit and halt registers.
//
// Outputs:
//   orders, order_sizes, order_count
//             the orders the event produced: the first *order_count
//             entries of orders, each order_sizes[i] bytes long.
//   book_valid, bid_price, ask_price, position, cash
//             the state the software cold path needs, after this event: the
//             top of book (book_valid: both sides present and not crossed),
//             the position (shares), and the cash (price units x shares).
//             The CPU's way of reading from the chip, like assignment 2's
//             mid, position, and cash registers.
extern "C" void market_maker_top(unsigned char kind, const unsigned char message[64],
                                 unsigned char size, unsigned long long now, long long credit,
                                 bool halt, unsigned char orders[4][64],
                                 unsigned char order_sizes[4], unsigned char* order_count,
                                 bool* book_valid, long long* bid_price, long long* ask_price,
                                 long long* position, long long* cash);
