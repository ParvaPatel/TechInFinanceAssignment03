# Assignment 3: project overview and study notes

*Written 2026-11-28. Previous: [00-plan.md](00-plan.md). Next: [02-build-setup.md](02-build-setup.md).*

## Contents

1. [What the application is](#1-what-the-application-is)
2. [How one event runs in hardware](#2-how-one-event-runs-in-hardware)
3. [HLS terms](#3-hls-terms)
4. [One market data message through the code](#4-one-market-data-message-through-the-code)
5. [The HLS port changes](#5-the-hls-port-changes)
6. [The cold path split](#6-the-cold-path-split)
7. [Explain-back questions](#7-explain-back-questions)

---

## 1. What the application is

### In short

Assignment 1's market maker, the same C++, is turned into a hardware circuit by a tool (Bambu) instead of being written by hand in SystemVerilog (Assignment 2). That circuit then goes through Assignment 2's flow for the ECP5 FPGA.

```
 design/*.cpp ──Bambu (make hls)──► build/hls/market_maker_top.v ──Yosys + nextpnr (make timing)──► ECP5
                                              │
                                              └──Verilator (make verify-rtl)──► run in the simulator, count cycles
 design/*.cpp ──g++ (make verify)──► run in the simulator as ordinary C++
```

### What moved where

| | Assignment 1 | Assignment 2 | Assignment 3 |
|---|---|---|---|
| Hot path (market data, execution reports) | C++ on the CPU | Hand-written pipeline on the FPGA | Assignment 1's C++, compiled to a circuit by Bambu |
| Cold path (volatility, credit, loss limit) | C++, on each timer | C++ on the CPU, through registers | Starts in hardware; may move to `software/` (section 6) |
| Latency is | Nanoseconds of wall-clock time | Clock cycles × clock period | Clock cycles × clock period |
| The order book | Order table + price ladder + cached best | Order table in block RAM + 16-level book in flip-flops | Assignment 1's book, its arrays now in block RAM |

### The files

| Folder | What it is | Ours to change? |
|---|---|---|
| `design/` | Assignment 1's `app/`, ported for HLS, plus `top.cpp` (the hardware function) | Yes, except `design/top.h` |
| `software/` | The software cold path, ordinary C++20 on the CPU | Yes |
| `sim/` | Assignment 1's simulator, exchange, scenarios and expected orders | No |
| `testbench/` | Runs the design as C++ or as the generated Verilog; counts cycles | No |
| `timing/` | The `make timing` report script | No |

---

## 2. How one event runs in hardware

**One function, one call per event.** `market_maker_top` ([design/top.cpp](../design/top.cpp)) is called once per market data message, execution report or timer tick. Bambu turns it into one circuit with a `start` input and a `done` output.

**The state lives in `static` objects** inside the function: the `MarketMaker`, its book, its order manager. In hardware they are registers and block RAM that keep their values between calls.

**The arguments arrive two ways** ([testbench/rtl_board.h](../testbench/rtl_board.h)):

| Argument | In hardware |
|---|---|
| Scalars: `kind`, `size`, `now`, `credit`, `halt` | Input wires, ready at the start |
| Pointers and arrays: `message`, `orders`, `order_sizes`, `order_count`, `book_valid`, `bid_price`, … | **An address.** The circuit reads and writes them over a memory bus, **one access per cycle**, and each answer comes a cycle later |

So every byte of the message the code reads, and every byte of an order it writes, is a bus access that costs cycles.

**A call, as the testbench runs it:**

```
 testbench                                circuit
 ─────────                                ───────
 put message bytes in its memory
 set kind, size, now, credit, halt  ───►  input wires
 pulse start  ──────────────────────────► state machine starts
                                          reads message over the bus ◄──► testbench memory
                                          ... runs the C++ step by step ...
                                          writes orders + status over the bus
 count cycles until done  ◄───────────────  done
 read orders + status back from its memory
```

**The cycles from `start` to `done` are the event's latency in cycles.** `make verify-rtl` reports their mean and maximum per kind of event, per scenario.

**The first event is reported separately.** It also runs the constructors of the `static` objects, which in hardware means clearing every table one word at a time (about 37,000 cycles in the starter).

---

## 3. HLS terms

Each with an example from this code. Assignment 2's terms (LUT, flip-flop, block RAM, multiplier, critical path, max clock frequency) are in [Assignment 2's notes/01](../../assignment02/notes/01-project-overview.md#2-hardware-terms).

| Term | Meaning | Example here |
|---|---|---|
| **High-level synthesis (HLS)** | A tool turns a C/C++ function into a circuit | Bambu turns `market_maker_top` into `market_maker_top.v` |
| **Datapath + state machine** | The circuit has two parts: the operators and registers that compute (datapath), and a controller that steps through the function one state at a time (state machine, FSM) | Each line of `Requote` becomes some operators, plus states that say when they run |
| **State = one clock cycle** | Each state of the state machine lasts one cycle. More states means more cycles | A loop of 64 iterations with 2 states each takes about 128 cycles |
| **Scheduling** | Deciding which operations run in which cycle, given the target clock period | With `HLS_CLOCK_PERIOD=10` (ns), Bambu fits as many operations into a cycle as it thinks fit in 10 ns |
| **Chaining** | Putting several dependent operations into one cycle, if they fit in the period | An add and a compare in the same state |
| **Binding / resource sharing** | Deciding which hardware operator does each operation. Two operations that never run in the same cycle can share one operator | Two multiplies in different states can use one multiplier. Sharing saves area but adds multiplexers |
| **Rolled vs unrolled loop** | Rolled: one copy of the loop body, run N times (small, slow). Unrolled: N copies, run at once (large, fast) | The 64-byte copy loop in `top.cpp` |
| **Loop pipelining** | Starting the next iteration before the current one finishes | A copy loop that does one access per cycle instead of one per two cycles |
| **Initiation interval (II)** | Cycles between the starts of two iterations (or two items) | II = 1 means a new iteration every cycle |
| **Memory interface** | How a pointer argument becomes bus accesses | `message[i]` is a read on the bus |
| **Soft-float** | Floating-point operations built out of integer logic, because the FPGA has no floating-point hardware | `std::log`, `std::sqrt` and every `double` multiply in `VolatilityEstimator` and `CalcCredit` ([pricing.h](../design/app/strategy/pricing.h)) |
| **Integer widths** | A 64-bit multiply needs several of the ECP5's 18×18-bit multiplier blocks | `price` and `shares` are `int64_t` / `uint64_t` |
| **Division by a constant** | Compilers replace `x / 100` with a multiply by a "magic" constant and a shift: cheaper in time, but it uses multipliers | `price / sim::kTickSize` in `TickIndex` and `RoundToTick` |
| **`HLS_CLOCK_PERIOD`** | The clock period Bambu schedules for. Shorter: fewer operations per cycle, so more cycles, at a higher clock. Longer: the opposite | Default 10 ns. Bambu uses an AMD chip's timing, which is faster than the ECP5's, so the real period from `make timing` comes out longer (design.pdf §4.2) |

---

## 4. One market data message through the code

What runs for an AddOrder (the most common message), in order. The "likely cost" column is a hypothesis from reading the code; Phase 2 ([03-baseline.md](03-baseline.md)) measures it.

| Step | Code | What it does | Likely cost in hardware |
|---|---|---|---|
| 1 | `top.cpp`: copy `message[0..63]` into `bytes` | 64 one-byte bus reads, then 64 writes into a local array | ~128+ cycles, every event |
| 2 | `OnMarketData`: `Decode<md::Header>` | Reads bytes 0–18 one at a time (`Load` in [wire_fields.h](../design/sim/messages/wire_fields.h)) | ~19 reads |
| 3 | Sequence check | Compares `header.sequence` with `next_sequence_` | Small |
| 4 | `Decode<md::AddOrder>` | Reads the header again, then bytes 19–39 | ~40 reads |
| 5 | `Book::Apply(AddOrder)` | Writes the order into `orders_[ref]`, adds its shares to the ladder at `price / 100`, updates the cached best | A few block RAM accesses; a division by 100 |
| 6 | `Requote` → risk checks | Halt? Book valid? | Small |
| 7 | `CalcMicroprice` | `(bid × ask_size + ask × bid_size) / (bid_size + ask_size)` | Two 64-bit multiplies and a **64-bit division** |
| 8 | `CalcCredit` | `2 × sqrt(variance) × mid`, rounded up | **Soft-float sqrt, multiplies and ceil, on every message**, though its inputs only change on a timer tick |
| 9 | `RoundToTick` × 2 | Rounds the bid down and the ask up to a cent | Divisions by 100 |
| 10 | `QuoteSide` × 2 → maybe `SendQuote` | Encodes an Enter or Replace into the session's `sent[]` array | Byte-by-byte stores |
| 11 | `top.cpp`: copy all 4 `sent[]` packets to `orders` | 4 × 64 = **256 one-byte bus writes, every event**, even when no order was sent | ~256+ cycles, every event |
| 12 | `top.cpp`: write the status outputs | 5 bus writes | Small |

---

## 5. The HLS port changes

design.pdf Table 1 lists what was changed so Bambu accepts the code. Each is marked `HLS port:` in the code (21 places). None of them was made to speed anything up.

| Change | Why Bambu needed it | Where |
|---|---|---|
| C++20 → C++14 (`std::span` → `sim::Bytes`, `std::byte` → `uint8_t`, …) | Bambu's C++ front end is C++14 | [wire.h](../design/sim/messages/wire.h), [market_maker.h](../design/app/market_maker.h) |
| Risk checks return a result instead of throwing | Hardware has no exceptions | [risk.h](../design/app/risk/risk.h), `Requote` |
| `Decode`/`Encode` field by field at byte offsets, not `memcpy` of a packed struct | HLS tools handle byte-to-struct copies poorly | [wire_fields.h](../design/sim/messages/wire_fields.h) (new) |
| `std::vector` → fixed arrays | No dynamic allocation in hardware | [book.h](../design/app/market_data/book.h), [orders.h](../design/app/execution/orders.h) |
| Smaller tables: refs < 1,024, prices < $110, quote history of 256 | At Assignment 1's sizes they'd need ~19 MB of RAM; the ECP5 has ~470 KB. **No range checks**: outside the limits the design is wrong | [config.h](../design/app/config.h) |
| `for (Quote* q : {&bid_, &ask_})` → loop over a side index | A list of pointers is a pointer to a pointer, which HLS rejects | [orders.cpp](../design/app/execution/orders.cpp) |
| Decision log and latency log do nothing | Hardware can't write files or read the clock | [decision_log.h](../design/app/execution/decision_log.h), [latency_log.h](../design/app/evaluation/latency_log.h) |
| `OrderEntrySession` collects orders instead of calling the simulator | The circuit can't call into the simulator; `top.cpp` returns the orders | [design/sim/runtime/simulator.h](../design/sim/runtime/simulator.h) |

**Table sizes, worked out** (from [config.h](../design/app/config.h), [book.h](../design/app/market_data/book.h)):

| Table | Entries | Bytes per entry (as declared) | Total |
|---|---|---|---|
| `Book::orders_` | 1,024 | 16 (price 8, shares 4, side 1, live 1, own 1, padding) | 16 KB |
| `bids_.shares_at_tick` | $110 / $0.01 = 11,000 | 8 (`uint64_t`) | 88 KB |
| `asks_.shares_at_tick` | 11,000 | 8 | 88 KB |
| `QuoteHistory` | 256 | 32–40 (time 8, side 1, price 8, shares 4, token 8, padding) | 8–10 KB |

These are calculated from the declarations, not measured. Padding depends on the target (Bambu compiles for a 32-bit one), and Bambu may lay memories out differently. The ladders are most of it.

---

## 6. The cold path split

Same idea as Assignment 2: the slow, rare, floating-point work runs on the CPU, and the chip only gets the results.

```
 timer tick:
   testbench ──Status (book_valid, bid, ask, position, cash)──► ColdPath::OnTimer   (software/, CPU, double is free)
   testbench ◄──Control (credit, halt)─────────────────────────
   testbench ──market_maker_top(kTimer, ..., credit, halt)────► chip stores the credit; halts if told to
```

**Why it can leave the orders unchanged.** In Assignment 1:
- the credit is computed in `Requote` on every message, from the variance and the sampled mid;
- both of those change **only** in `OnTimer`.

So the credit is constant between two timer ticks. Computing it once per tick, in software, and keeping it in a register gives the same number on every message. Before the first tick, Assignment 1's credit is `max(kMinCredit, ceil(2 × sqrt(0) × 0))` = `kMinCredit` = 100, so the register starts at 100.

**The loss limit** uses the position and cash after the latest event, which the chip already outputs, and the sampled mid, which the software now keeps. If it trips, the software returns `halt`, and the chip halts in that same timer event, as Assignment 1 does.

---

## 7. Explain-back questions

1. Walk one AddOrder through `market_maker_top`. Which steps are bus accesses, which are block RAM, which are arithmetic?
2. Why does reading `message[i]` cost cycles, when in Assignment 2 the parser decoded a whole message in one cycle?
3. What is a state in the generated state machine, and what decides how many states a line of C++ becomes?
4. Why does `double` arithmetic cost multipliers on an FPGA?
5. Why can the credit be computed on the timer instead of on every message without changing any order?
6. What does the first event do that the others don't, and why does it take ~37,000 cycles?
7. What is the trade-off in `HLS_CLOCK_PERIOD`?
