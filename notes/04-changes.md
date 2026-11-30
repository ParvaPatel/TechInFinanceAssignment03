# The changes, one at a time, with their measurements

*Written 2026-11-28. Previous: [03-baseline.md](03-baseline.md).*

Every number here was first measured on a scratch copy built step by step from the starter, then **re-measured on the real repo for every step** as it was committed and tagged (`step-1-cold-path` … `step-10-unroll-order-copy`): all cycle counts and every `make timing` result came out identical. The only exception is step 3, whose `make timing` doesn't finish (section 4). Cycles come from `make verify-rtl` (all 7 scenarios); resources and clock frequency come from `make timing`. **Latency in ns = cycles × minimum clock period, calculated**, never measured directly.

## The ten steps in plain words

| Step | What we did, in plain words | What it bought us |
|---|---|---|
| 1 | Moved the volatility, credit and loss-limit maths off the chip onto the CPU, which sends just the answer with each timer tick | Floating-point maths is expensive in hardware: multipliers 313 → 212 |
| 2 | Deleted the quote history and its end-of-day check, which only wrote to a log that does nothing in hardware | A table less to store and clear: start-up 36,846 → 28,108 cycles |
| 3 | Used 32-bit numbers instead of 64-bit wherever the values provably fit | Smaller maths needs far fewer multipliers: 212 → 132, under the chip's 156, but it still wouldn't route |
| 4 | Replaced the one real division with a simple 21-step "shift and subtract" version | Removed the 28-multiplier divider: **the design fits the chip** at 27.3 MHz, ≈ 36.5 µs per message |
| 5 | Copied in only the bytes of each message, and out only the orders actually sent | Stopped ~900 wasted memory accesses per event: 997 → 233 cycles, ≈ 7.9 µs |
| 6 | Gave the order book's three big tables their own memories instead of one shared block | The tables start out zeroed by the chip itself: start-up 27,292 → 168 cycles |
| 7 | Read the incoming message 8 bytes at a time instead of 1 | The bus is 64 bits wide, so 8× fewer reads: 237 → 159 cycles |
| 8 | Wrote the outgoing orders 8 bytes at a time instead of 1 | Same idea on the way out: 159 → 100 cycles, worst case 576 → 198 |
| 9 | Told Bambu to plan for a 20 ns clock instead of 10 ns (one Makefile line) | Bambu fits more work into each step, at the same real clock: 100 → 88 cycles, ≈ 2.95 µs |
| 10 | Unrolled the small loop that writes each order out (always 4 steps, with a check) | Same cycles, but a shorter slowest wire path: clock 29.85 → **31.48 MHz**, ≈ **2.80 µs** |

**In one line:** steps 1–4 made the design small enough to fit the chip, and steps 5–10 made it fast, from ~36.5 µs to ~2.8 µs per market data message (about 13×, calculated). Cycles are market data means; µs are calculated (cycles × period).

**Final clean check (2026-11-29):** on a fresh `git archive` export of tag `step-10-unroll-order-copy`, after `make clean`: `make verify` 7/7 pass, `make verify-rtl` 7/7 pass, `make timing` 31.48 MHz with the same resources as the table below.

## Contents

1. [Results table](#1-results-table)
2. [Step 1: the cold path in software](#2-step-1-the-cold-path-in-software)
3. [Step 2: remove the quote history](#3-step-2-remove-the-quote-history)
4. [Step 3: narrow the integer arithmetic](#4-step-3-narrow-the-integer-arithmetic)
5. [Step 4: a division without multipliers](#5-step-4-a-division-without-multipliers)
6. [Step 5: copy only the bytes the event uses](#6-step-5-copy-only-the-bytes-the-event-uses)
7. [Step 6: the book's tables in their own memories](#7-step-6-the-books-tables-in-their-own-memories)
8. [Step 7: read the message as 64-bit words](#8-step-7-read-the-message-as-64-bit-words)
9. [Step 8: write the orders as 64-bit words](#9-step-8-write-the-orders-as-64-bit-words)
10. [Bambu's clock period and chaining](#10-bambus-clock-period-and-chaining)
11. [What didn't work](#11-what-didnt-work)
12. [Step 10: the order copy unrolled](#12-step-10-the-order-copy-unrolled)

---

## 1. Results table

**Cycles** (`make verify-rtl`): mean over every event of that kind in all 7 scenarios (weighted by event count), and the worst single event.

| Step | Market data mean / worst | Execution report mean / worst | Timer mean | First event |
|---|---|---|---|---|
| Starter | 1,048 / 1,247 | 1,036 / 1,150 | 1,005 | 36,848 |
| 1. Cold path in software | 1,026 / 1,213 | 1,009 / 1,118 | 907 | 36,846 |
| 2. No quote history | 1,022 / 1,187 | 1,006 / 1,105 | 904 | 28,108 |
| 3. Narrow arithmetic | 1,007 / 1,163 | 997 / 1,086 | 904 | 28,105 |
| 4. Division without multipliers | 997 / 1,152 | 986 / 1,074 | 904 | 28,105 |
| 5. Copy only what's used | 233 / 646 | 216 / 428 | 31 | 27,292 |
| 6. Tables in their own memories | 237 / 653 | 216 / 430 | 31 | **168** |
| 7. Message read as words | 159 / 576 | 129 / 339 | 31 | 91 |
| 8. Orders written as words | 100 / 198 | 93 / 150 | 30 | 91 |
| 9. Bambu at 20 ns | 88 / 182 | 80 / 136 | 29 | 90 |
| **10. Order copy unrolled (final)** | **88 / 182** | **80 / 136** | 29 | 90 |

**Resources and clock** (`make timing`):

| Step | Multipliers (of 156) | Logic cells (of 83,640) | Flip-flops | Block RAM (of 208) | Max clock | Market data latency, mean / worst (calculated) |
|---|---|---|---|---|---|---|
| Starter | **313 (200%)** | 72,057 (86%) | 31,870 | 122 (58%) | doesn't fit | — |
| 1 | 212 (135%) | 50,510 (60%) | 22,536 | 108 (51%) | doesn't fit | — |
| 2 | 212 (135%) | 46,539 (55%) | 21,990 | 100 (48%) | doesn't fit | — |
| 3 | 132 (84%) | 41,580 (49%) | 17,781 | 56 (26%) | fits, but routing didn't converge (stopped after 2,080 s of routing, 145,308 wires still overused) | — |
| 4 | 31 (19%) | 38,185 (45%) | 16,331 | 56 (26%) | 27.33 MHz (36.59 ns) | 36.5 µs / 42.2 µs |
| 5 | 31 (19%) | 38,294 (45%) | 15,877 | 56 (26%) | 29.44 MHz (33.97 ns) | 7.9 µs / 21.9 µs |
| 6 | 32 (20%) | 35,458 (42%) | 14,946 | 64 (30%) | 29.65 MHz (33.73 ns) | 8.0 µs / 22.0 µs |
| 7 | 28 (17%) | 35,300 (42%) | 14,819 | 64 (30%) | 29.09 MHz (34.38 ns) | 5.5 µs / 19.8 µs |
| 8 | 28 (17%) | 28,820 (34%) | 11,205 | 64 (30%) | 30.40 MHz (32.89 ns) | 3.3 µs / 6.5 µs |
| 9. Bambu at 20 ns | 28 (17%) | 24,907 (29%) | 9,927 | 64 (30%) | 29.85 MHz (33.50 ns) | 2.95 µs / 6.10 µs |
| **10. Order copy unrolled (final)** | **28 (17%)** | **25,012 (29%)** | **10,016** | **64 (30%)** | **31.48 MHz (31.77 ns)** | **2.80 µs / 5.78 µs** |

---

## 2. Step 1: the cold path in software

| | |
|---|---|
| **What** | Assignment 1's `OnTimer` maths (sample the mid, EWMA volatility, credit, loss limit) moves to `software/cold_path.cpp`. The hardware keeps a `credit_` register, set from the `credit` input on each timer, and latches the loss limit when `halt` arrives |
| **Why** | Floating point on an FPGA is "soft-float": `log`, `sqrt` and every `double` multiply built from integer logic and multipliers. In software on the CPU it costs nothing in hardware |
| **Why the orders don't change** | Assignment 1 computes the credit in `Requote`, on every message, from the variance and the sampled mid, and **both only change in `OnTimer`**. So the credit is constant between ticks: computing it once per tick gives the same number for every message. Before the first tick it is `max(100, ceil(2·√0·0))` = 100, the register's start value. The loss limit uses the position and cash after the latest event, which the chip already outputs |
| **Evidence** | Multipliers 313 → 212; logic 86% → 60%; `sqrt` (88 estimated DSPs) and the float multiply (12) gone from `bambu.log`. Cycles barely change (market data 1,048 → 1,026): the soft-float ran only 2–19 cycles (`sqrt`) per message |
| **Alternatives** | Keep it in hardware in fixed-point integers: still needs `log` and `sqrt`, as integer approximations, which would change the credit slightly, and so the orders. Software is exact (the same `double` maths as Assignment 1) and is what the assignment and design.pdf §3.1 offer |
| **Trade-off** | The credit is only as fresh as the last timer tick, exactly as in Assignment 1. The chip depends on the CPU for the credit and the loss limit, as in Assignment 2 |
| **Likely questions** | Why is it safe to compute the credit less often? What does the chip use before the first tick? Where does the loss limit trip now, and in which event do the cancels go out? (The same timer event as Assignment 1.) |

---

## 3. Step 2: remove the quote history

| | |
|---|---|
| **What** | `QuoteHistory` (256 records), the `push_back` in `SendQuote`, and `Reconcile` are deleted |
| **Why** | Their only output was `decisions_.Note(…, "RECONCILE mismatch")`, and the HLS port already made the decision log do nothing (design.pdf Table 1). In hardware they were a table to clear at start-up, a write on every quote, and a loop on every timer, for no effect |
| **Evidence** | First event 36,846 → 28,108 cycles (no history to clear); logic 60% → 55%; block RAM 108 → 100. Orders unchanged (`make verify`, `make verify-rtl`) |
| **Alternatives** | Move the reconciliation to software: the software only sees the chip's status outputs, not the orders, so it couldn't check them without changing `top.h` |
| **Trade-off** | No self-check of sent quotes. In this design that check could never report anything anyway |

---

## 4. Step 3: narrow the integer arithmetic

| | |
|---|---|
| **What** | Book sizes and ladder entries `uint64_t` → `uint32_t`; `TickIndex` divides an unsigned 32-bit price; `RoundToTick` works in `int32_t`; the microprice's products and `OnExecuted`'s `shares * price` are 32 × 32-bit multiplies into 64 bits |
| **Why** | The ECP5's multipliers are 18 × 18 bits. A 64-bit multiply needs several of them, and every `/ 100` is compiled as a multiply by a "magic" reciprocal at the operand's width. The values never need 64 bits (bounds in [03-baseline.md §3](03-baseline.md#3-where-the-multipliers-go)) |
| **Why it's exact** | Prices are positive and below `kMaxPrice` (< 2²¹), which the design already assumes. A level holds at most 1,024 orders × 1,000,000 shares ≈ 1.0 × 10⁹ < 2³², and the exchange enforces the share limit on every participant's orders. Each microprice product is < 2⁵³, so their sum fits in 64 bits. Quote prices are fair value ± credit: far inside `int32_t`, and signed, so rounding works exactly as before |
| **Evidence** | Multipliers 212 → **132: under 156**. Block RAM 100 → 56 (the ladders halve). But `make timing` did not finish: after 2,080 s of routing, 145,308 wires were still overused and barely falling, so it was stopped. The remaining 28-unit 64-bit divider (Newton–Raphson) is a dense block of multipliers that's hard to route |
| **Alternatives** | Bambu could narrow the widths itself only if it knew the bounds, which come from the exchange's rules and the design's limits, not from the code. The types are where that knowledge goes |
| **Trade-off** | Correct only inside the limits the design already assumes (prices below $110, refs below 1,024). Outside them the design was already wrong (no range checks) |

---

## 5. Step 4: a division without multipliers

| | |
|---|---|
| **What** | `CalcMicroprice`'s `/` is replaced by `DivideBelow2To21`: 21 steps of shift-and-subtract (restoring division), one quotient bit per step |
| **Why** | Bambu's default division (`--hls-div=NR`, Newton–Raphson) builds a 64-bit divider from 28 multiplier units. But the quotient here is a weighted average of the bid and the ask, so it lies between them, below 2²¹: only 21 quotient bits are needed, and restoring division needs only compares and subtracts |
| **Why it's exact** | Restoring division is exact whenever the quotient fits in the bits it produces (dividend < divisor × 2²¹). The divisor is < 2³³, so `divisor << 20` fits in 64 bits |
| **Evidence** | Multiplier units 70 → 42 in the Verilog; on the ECP5 132 → **31**; routes in 16 minutes, 27.33 MHz. Also 10 cycles faster per message (1,007 → 997) |
| **Alternatives, measured** | Bambu's own division options, on step 3's plain `/` (`make hls BAMBU_FLAGS=--hls-div=…`, then `make verify-rtl`): <br>• `NR` (default, Newton–Raphson): 70 multiplier units, basic market data 1,017 cycles <br>• `as` (align divisor, shift dividend): **42 units, 1,009 cycles** <br>• `nr1` (non-restoring, one bit per step): 40 units, 1,056 cycles <br>• this step's `DivideBelow2To21`: 42 units, 1,006 cycles <br>So **the gain comes from avoiding Newton–Raphson**, and Bambu's `as` option gets almost all of it too. The 21-bit bound saves only ~3 cycles over `as` |
| **Why the code, not the flag** | Equal in effect, but the flag changes every division in the design and lives in the Makefile, outside `design/`; the code keeps the choice, and the reason it's exact, next to the one division that needs it |
| **Trade-off** | Exact only while the quotient is below 2²¹, which the price limit guarantees |

---

## 6. Step 5: copy only the bytes the event uses

| | |
|---|---|
| **What** | `top.cpp` copies in only `size` bytes of the message (none for a timer), and copies out only the `sent_count` orders, each only its own `size` bytes |
| **Why** | Every byte read from `message` or written to `orders` is a memory access over the bus, a cycle or more each. The starter copied 64 bytes in and 4 × 64 bytes out on every event, even when no order was sent. `top.h` says only `*order_count` orders of `order_sizes[i]` bytes are read |
| **Evidence** | Market data 997 → **233** cycles, timers 904 → 31. Clock 27.33 → 29.44 MHz. **Latency 36.5 µs → 7.9 µs** (calculated) |
| **Trade-off** | None in behaviour. The bytes not written are never read |

---

## 7. Step 6: the book's tables in their own memories

| | |
|---|---|
| **What** | `Book::orders_`, `bids_` and `asks_` become `static` members, defined in `book.cpp` |
| **Why** | Bambu stores each variable as one memory. The `MarketMaker` was one object, so it was one 104 KB block RAM: tables and scalars behind a single port, and built from so many block RAMs that its output multiplexer was the start of step 4's critical path. As separate (static) variables, each table is its own memory. Static storage starts zeroed, so the block RAMs are initialised when the chip is configured and nothing clears them at start-up |
| **Evidence** | First event 27,292 → **168** cycles. Hot-path cycles unchanged (233 → 237). Clock 29.44 → 29.65 MHz, inside the noise: splitting the object did not raise the clock, because by now the critical path is the shared memory bus (section 10), not the big memory's output multiplexer. Block RAM 56 → 64: each of the separate memories is rounded up to whole block RAMs |
| **Alternatives** | *Not tested:* whether a Bambu option could split the object for us. `--memory-allocation-policy` only chooses between block RAM and external memory (`--help`), not how an object is divided |
| **Trade-off** | Only one `Book` can exist, which is true of the design anyway |

---

## 8. Step 7: read the message as 64-bit words

| | |
|---|---|
| **What** | `top.cpp` reads the message as 8 × 64-bit words in a fully unrolled loop; `sim::Bytes` holds words; `Load` extracts a field with shifts, from one word or two |
| **Why** | The bus is 64 bits wide (`bambu.log`: "DATA bus bitsize: 64") but was used a byte at a time: 40 reads for an AddOrder instead of 5. With constant indices, the words live in registers and every `Load` is just wiring |
| **Evidence** | Market data 237 → **159** cycles, execution reports 216 → 129 |
| **First attempt (slower)** | `memcpy(&words[w], message + 8 * w, 8)` in a loop of `(size + 7) / 8` iterations made it **worse** (basic's market data mean 252 → 313): Bambu turned each `memcpy` into a call to its own byte-copying routine (`__internal_bambu_memcpy` in `bambu.log`), and the variable trip count kept `words` in a RAM. Fixed by reading through a `may_alias` 64-bit pointer type and a constant 8-iteration unrolled loop |
| **Trade-off** | Always reads 8 words (64 bytes, which the interface guarantees exist), even for a 27-byte message |

---

## 9. Step 8: write the orders as 64-bit words

| | |
|---|---|
| **What** | `Packet` holds 64-bit words; `Store` writes a field into them with shifts (the mirror of `Load`); `top.cpp` writes each sent order a word at a time |
| **Why** | Same as step 7, on the way out: an EnterOrder was 25 byte stores into the session's RAM, then 25 byte reads and 25 bus writes. Now its fields are assembled in registers and written as 4 words |
| **Evidence** | Market data 159 → **100** cycles, **worst 576 → 198**. 30.40 MHz. Multipliers 28, logic 34%. **Latency 3.3 µs mean, 6.5 µs worst** (calculated) |
| **Critical path** | From a ladder's block RAM output (5.83 ns clock-to-output), through the main state machine's next-state logic (a branch on the value just read), into `Requote`'s state machine across the chip: 32.89 ns, of which 22.00 ns is routing (`pnr.log`). The clock has stayed at 27–30 MHz since step 4: the latency gains from step 5 on are all fewer cycles |
| **Trade-off** | The last word of an order may carry zero bytes past its size; nothing reads them |

---

## 10. Bambu's clock period and chaining

*(To be completed when the timing runs finish.)*

Cycles for step 8 at different `HLS_CLOCK_PERIOD` values, and with `--do-not-chain-memories`:

| Variant | Market data mean / worst | Execution report mean | Max clock | Latency mean / worst (calculated) |
|---|---|---|---|---|
| 5 ns | 157 / 310 | 151 | 30.37 MHz (32.93 ns: 5.18 logic, 27.74 routing) | 5.2 µs / 10.2 µs: **worse** |
| **10 ns (default)** | 100 / 198 | 93 | 30.40 MHz | 3.3 µs / 6.5 µs |
| 15 ns | 94 / 189 | 86 | 29.51 MHz (33.89 ns) | 3.2 µs / 6.4 µs: 2–3% better than 10 ns, inside placement noise? (seeds below) |
| **20 ns (chosen, tag `step-9-clock-20ns`)** | 88 / 182 | 80 | 29.85 MHz (33.50 ns: 5.57 logic, 27.93 routing) | **2.95 µs / 6.10 µs: best** |
| 22 ns | 88 / 182 | 80 | not run (same cycles as 20 ns in every scenario) | — |
| 25 ns | 87 / 181 | 79 | 28.32 MHz (35.31 ns) | 3.07 µs / 6.39 µs: one cycle fewer, inside the noise; the run also took 34 min to route |
| 20 ns, `--do-not-chain-memories` | 109 / 238 | 97 | 31.36 MHz (31.89 ns) | 3.48 µs / 7.59 µs: fastest clock, but 24% more cycles |
| 30 ns | 85 / 179 | 78 | 25.96 MHz (38.52 ns: **18.07 logic**, 20.46 routing) | 3.3 µs / 6.9 µs: worse, the clock drops |

**Chosen: 20 ns.** Set as the Makefile default (`HLS_CLOCK_PERIOD ?= 20`, the only line changed outside `design/` and `software/`; the rules allow changing Bambu's options). Fewer states also means less logic: 34% → 29% of the logic cells, 13% → 11% of the flip-flops.
| 10 ns, `--do-not-chain-memories` | 118 / 250 | 107 | 33.39 MHz (29.95 ns) | 3.5 µs / 7.5 µs: worse (the faster clock doesn't pay for 18–26% more cycles) |

**Placement noise.** The same netlist placed and routed with different seeds (nextpnr `--seed`, same arguments as `make timing` otherwise; logs in the scratchpad `results/seeds/`):

| Bambu period | Default seed | Seeds 11, 22, 33 | Range | Mean |
|---|---|---|---|---|
| 10 ns | 30.40 MHz | 29.82, 28.92, 30.50 | 28.92–30.50 | 29.91 |
| 15 ns | 29.51 MHz | 29.87, 30.46, 30.45 | 29.51–30.46 | 30.07 |
| 20 ns | 29.85 MHz | 28.72, 30.04, 29.79 | 28.72–30.04 | 29.60 |

At 20 ns the clock is again the same within the noise, and market data takes 88 cycles instead of 100: with the mean clock of each, 100 / 29.91 MHz = 3.34 µs at 10 ns against 88 / 29.60 MHz = 2.97 µs at 20 ns, about 11% lower (calculated). **Decided: 20 ns**, by changing the Makefile's `HLS_CLOCK_PERIOD ?= 10` to `?= 20` (tag `step-9-clock-20ns`).

So **the clock varies by about ±0.8 MHz (±5%) from placement alone**, and 10 ns and 15 ns give the same clock within that noise. The cycle counts, though, are exact and don't vary: 15 ns takes 6% fewer cycles. So 15 ns is genuinely ~6% faster, from cycles, not from the clock.

**Cycles at longer periods** (step 8, `make verify-rtl`, all 7 PASS):

| Period | 5 | 10 | 15 | 20 | 25 | 30 |
|---|---|---|---|---|---|---|
| Market data mean / worst | 157 / 310 | 100 / 198 | 94 / 189 | 88 / 182 | 87 / 181 | 85 / 179 |
| Execution report mean | 151 | 93 | 86 | 80 | 79 | 78 |

**The trade-off (design.pdf §4.3):** a shorter period makes Bambu put fewer operations in each cycle, so more cycles at a higher clock; a longer one does the opposite. Bambu schedules with an AMD chip's timing, faster than the ECP5's, so a 10 ns schedule comes out at ~33 ns here. Only cycles × the ECP5's period counts.

**Finding: at 5 ns the clock does not get faster** (30.37 MHz against 30.40 at 10 ns), so the 57% more cycles are pure loss. The critical path shows why: 27.74 of its 32.93 ns is routing, from `Requote`'s state machine onto Bambu's **shared memory bus** (`Mout_addr_ram`, `Mout_data_ram_size`, `Mout_we_ram`), through the address decoding, to block RAMs across the chip. Bambu hangs every memory and every function on one bus, because it can't prove at compile time which memory a pointer points into (`bambu.log`: "Spec accesses data having an address unknown at compile time"). The period Bambu schedules for doesn't change that wire; only the memory structure would.

---

## 11. What didn't work

| Attempt | Result | Why |
|---|---|---|
| Step 3 alone | Fits by count (132 multipliers) but doesn't route | The 64-bit Newton–Raphson divider's multipliers |
| Step 7 with `memcpy` | basic's market data 252 → 313 cycles (worse) | `memcpy` became a call to Bambu's byte-copy routine |
| `#pragma unroll` on `DivideBelow2To21`'s 21-step loop (on step 8) | Identical cycles in all 7 scenarios | The compiler already unrolls a fixed 21-iteration loop at `-O2` |
| Inline `Requote` and `Book::Reduce` into the top level, to save the start/done handshake of a separate sub-circuit (on step 8) | `--panda-parameter=inline-max-cost=100000` and `--inline-fname=…`: no effect (Bambu kept them separate). `__attribute__((always_inline))` in C++: inlined, market data mean 100 → 97 but worst 198 → 202, multiplier units 23 → 35, and two new g++ warnings | Spending area for speed, as the lecture suggests, but here the gain is ~3% on average and none in the worst case |
| Loop pipelining (an initiation interval) | Not applicable | The block handles one event per call (the testbench waits for `done`), so there's no stream of items to overlap. The one long loop left, `RecomputeBest`'s ladder scan, decides whether to continue from the value it just read from block RAM: the "control feedback" the lecture describes, which no pipeline pragma can remove |

### Lecture 10's loop and retiming ideas, tried on the final design

Run on scratch branches from `step-9-clock-20ns` (never merged; raw data in `data/exp-*`). Bambu 2024.10 has no loop-pipelining pragma: it pipelines whole functions (`--pipelining=<function>[=II]`, `--help`), so "pipelining a loop" means making the work its own function and pipelining that.

| Experiment (branch) | Change | Market data mean / worst | Exec. reports mean / worst | Result |
|---|---|---|---|---|
| Final design | — | 88 / 182 | 80 / 136 | |
| `exp-unroll-order-copy` | The order-copy loop as a fixed 4-word loop with a guard and `#pragma unroll` (the largest order, a Replace, is 29 bytes = 4 words) | 88 / 182 | 80 / 136 | **Cycles identical in all 7 scenarios** (the copies can't overlap: each word is a block-RAM read and a bus write, one access per cycle each, `MEM_ACC_11`). **But the clock is faster:** 31.48 MHz (31.77 ns) against 29.85, and over 4 placements 30.80–31.84 MHz (mean 31.36) against the final design's 28.72–30.04 (mean 29.60): **no overlap, so not placement noise.** Latency with the mean clocks: 88 / 31.36 MHz = **2.81 µs** against 2.97 µs (−5.6%, calculated). Mechanism, *not fully traced*: both critical paths run main state machine → shared memory bus (`Mout_addr_ram` …) → a ladder's block-RAM input; the unrolled path is 1.7 ns shorter even though its state machine is *larger* (246 states against 231, 7,567 flip-flops against 7,305, `bambu.log`). Likely: each write's bus address becomes a constant offset per state, instead of loop-counter arithmetic (`8 * i + w`, trip count `(size + 7) / 8`), so the logic feeding the bus address is shallower |
| `exp-loop-pipeline` A | `DivideBelow2To21` and `RecomputeBest` made separate functions (`noinline`), not pipelined: the fair baseline for B and C | 88 / 187 | 82 / 141 | 2–5 cycles slower: each call is a start/done handshake between state machines |
| `exp-loop-pipeline` B | A + `--pipelining=…DivideBelow2To21…` (II = 1) | 88 / 187 | 82 / 141 | **Cycles identical to A.** Pipelining raises throughput (one new division per cycle); called once per event, its latency doesn't change. **And the clock is slower:** 28.50 MHz (35.09 ns), now **16.48 ns of logic** (the final design: 5.57): the pipelined divider's stages are long chains sized for Bambu's 20 ns AMD timing, which the ECP5 runs slower. Latency 88 × 35.09 ns = 3.09 µs (worse) |
| `exp-loop-pipeline` C | A + `--pipelining=…RecomputeBest…` | — | — | **Bambu fails**: `error -> This point should never be reached - not expected from S_5 to S_10 … Please report bugs` (`data/exp-pipeline-C-pipeline-ladder-scan/bambu-error.txt`). Its function pipelining can't handle a function whose control flow loops back on itself, as the scan does: each step decides whether to continue from the value it just read (the lecture's control feedback) |
| `exp-retiming`, 1st try | Same Verilog as the final design; Yosys `synth_ecp5 -retime`, then the same nextpnr command as `make timing`. Not submittable: the synthesis command is in the Makefile | 88 / 182 | 80 / 136 | **Not a result.** Every count came out *identical* to the final design (29.85 MHz, 24,907 cells, 9,927 flip-flops), which is what prompted a check: in Yosys 0.70 `synth_ecp5` is a wrapper for `synth_lattice`, which has **no `-retime` option** (`yosys -h synth_lattice`); the flag was accepted silently and did nothing |
| `exp-retiming`, 2nd try | The same, with `-dff` (`synth_lattice`: "run 'abc9' with -dff option": ABC9 also optimises across flip-flops, where retiming happens) | 88 / 182 | 80 / 136 | **No gain:** 29.97 MHz (33.37 ns) against 29.85, inside the noise; latency 2.94 µs against 2.95. It did take effect: synthesis took 957 s instead of ~2 min, and the critical path changed shape, **11.28 ns logic + 22.09 ns routing** (final design: 5.57 + 27.93). The total barely moved: moving registers across logic can't shorten a path that is mostly wire. 25,109 cells, 9,785 flip-flops |

---

## 12. Step 10: the order copy unrolled

| | |
|---|---|
| **What** | In `top.cpp`, the loop that writes each sent order out (`(size + 7) / 8` words) becomes a fixed 4-word loop with `#pragma unroll` and a guard `if (w < (size + 7) / 8)`. The largest order, a Replace, is 29 bytes, so 4 words always suffice |
| **Where it came from** | Lecture 10's point that loops are where HLS tuning happens. Tried on the scratch branch `exp-unroll-order-copy` (section 11), first only for cycles |
| **Evidence** | **Cycles identical** in all 7 scenarios (market data 88 / 182, execution reports 80 / 136). **Clock faster:** 29.85 → 31.48 MHz (`make timing`, on the real repo, identical to the branch). Over 4 placements each: 30.80–31.84 MHz (mean 31.36) against 28.72–30.04 (mean 29.60), **no overlap**, so it is not placement noise. Latency 2.95 → **2.80 µs mean, 6.10 → 5.78 µs worst** (calculated, default placement); with the 4-placement means, 2.97 → 2.81 µs (−5.6%) |
| **Why, as far as measured** | Not from fewer cycles: the copies can't overlap (one access per cycle on the block RAM and on the bus). Not from a smaller state machine either: it is slightly *larger* (246 states against 231; 7,567 flip-flops against 7,305, `bambu.log`). Both critical paths run main state machine → shared memory bus (`Mout_addr_ram` …) → a ladder's block-RAM input, and the unrolled one is 1.7 ns shorter. **Likely, not traced gate by gate:** each write's bus address is now a constant offset in its own state, not loop-counter arithmetic (`8 * i + w`, with a trip count computed at run time), so the logic that drives the bus address is shallower |
| **Trade-off** | A few more states and flip-flops (+105 logic cells, +89 flip-flops). The guard keeps exactly the same writes as before, so no extra bus accesses |
| **Likely questions** | Why does unrolling help when the cycles don't change? (The clock, not the cycles: the critical path is the bus address logic.) How do you know it isn't placement luck? (4 placements each, no overlap.) Why only 4 words? (The largest order is 29 bytes) |
