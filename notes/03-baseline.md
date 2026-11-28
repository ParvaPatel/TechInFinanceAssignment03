# The starting point: where the multipliers, the memory and the cycles go

*Written 2026-11-28. Previous: [02-build-setup.md](02-build-setup.md). Next: [04-changes.md](04-changes.md).*

## Contents

1. [Summary](#1-summary)
2. [Method: three places to look](#2-method-three-places-to-look)
3. [Where the multipliers go](#3-where-the-multipliers-go)
4. [Where the memory goes](#4-where-the-memory-goes)
5. [Where the cycles go](#5-where-the-cycles-go)
6. [What it means for the changes](#6-what-it-means-for-the-changes)

---

## 1. Summary

| Question | Answer | Evidence |
|---|---|---|
| Why 313 multipliers? | About a third is soft-float (the cold path's `sqrt`, `log`, `double` multiplies). **The rest is 64-bit integer arithmetic**: one 64-bit division in `CalcMicroprice` (28 multiplier units), every `price / 100` (a "magic number" multiply, 2 units each, copied into every inlined call site), and three 64 × 64 multiplies | Multiplier units listed from `build/hls/market_maker_top.v` (section 3); `make timing` after removing only the floats: 313 → 212 |
| Why 58% of the block RAM? | The two price ladders (11,000 levels × 8 bytes each) and the order table. And **the whole `MarketMaker` object, 200 KB, is one single memory**, scalars included | Memory list from the generated Verilog (section 4) |
| Why ~1,000 cycles per event? | **~900 cycles are `top.cpp` copying the message in and the orders out, one byte per memory access, on every event**: 64 bytes in, 4 × 64 bytes out, even when nothing is sent | Timer ticks, which barely run any strategy code, take ~900–1,000 cycles too; removing the copies takes a timer from 904 to 30 cycles (section 5) |

---

## 2. Method: three places to look

| Source | What it shows | How |
|---|---|---|
| `build/hls/bambu.log` | Per function: Bambu's estimate of DSP blocks, states, cycles | `grep -E 'information for function|Estimated number of DSPs'` |
| `build/hls/market_maker_top.v` | Every multiplier unit Bambu instantiated (`mult_expr_FU`, `ui_mult_expr_FU`), with its bit widths and the function it sits in; every memory (`ARRAY_1D_STD_*`) with its size | A short Python script that lists them (kept in the scratchpad, `scripts/mults.py`, `scripts/mems.py`) |
| `build/timing/pnr.log` | What the ECP5 actually needs (`MULT18X18D`, `DP16KD`, `TRELLIS_COMB`, `TRELLIS_FF`), and the critical path | `make timing`, then `timing/report.sh` |

**Why Bambu's DSP estimate isn't the answer.** Bambu estimates DSPs for an AMD chip (its DSP blocks are 25 × 18 bits), and its estimates add up to 484 for the starter. The ECP5's multipliers are 18 × 18 bits, and Yosys maps them itself, so the real count (313) only comes from `make timing`. The estimates are still useful for *where* the multipliers are.

---

## 3. Where the multipliers go

### Bambu's estimate per function (starter)

| Function | Estimated DSPs | What's in it |
|---|---|---|
| `market_maker_top` (with everything inlined into it) | 176 | The handlers' 64-bit divisions by 100 and 64 × 64 multiplies |
| `sqrt` | 88 | Soft-float: the credit's `std::sqrt` |
| `__divdi3` | 84 | The 64-bit signed division in `CalcMicroprice` |
| `Requote` | 72 | `CalcMicroprice`'s products, `RoundToTick`'s divisions |
| `Book::Reduce` | 52 | `TickIndex`'s `price / 100` |
| `__float_mul` | 12 | Soft-float multiply (shared by `log`, the credit, the variance) |

### The multiplier units themselves (cold path already in software, step 1)

| Units | Widths | Where | From which C++ |
|---|---|---|---|
| 28 | 32 × 32 | `__divdi3` | `CalcMicroprice`'s one `/`. Bambu's default 64-bit division is Newton–Raphson: it refines a reciprocal with multiplies |
| 40 | pairs of 33 × 32 and 32 × 32 | `market_maker_top`, `Book::Reduce`, `Requote` | Every 64-bit `x / 100` (`TickIndex`, `RoundToTick`). A division by a constant is compiled as a multiply by a "magic" reciprocal; at 64 bits on Bambu's 32-bit target, each needs a pair. Inlining copies it into every call site |
| 3 | 64 × 64 | `Requote` (2), `market_maker_top` (1) | `CalcMicroprice`'s two products; `shares * price` in `OrderManager::OnExecuted` |

**The key observation: none of these need 64 bits.**

| Value | Bound | Why | Fits in |
|---|---|---|---|
| A price in the book | positive, below `kMaxPrice` = 1,100,000 | The exchange rejects non-positive prices; the design already assumes < $110 (design.pdf Table 1) | 21 bits |
| Shares at one price level | ≤ 1,024 orders × 1,000,000 = 1.024 × 10⁹ | Order refs are below 1,024 (`kMaxOrderRefs`); the exchange rejects any order above `kMaxOrderShares` = 1,000,000, for every participant (`Exchange::IsValidShares`, called for all orders in `exchange_.Process`) | 32 bits, unsigned |
| The microprice | between the bid and the ask | It is a weighted average of the two | 21 bits |
| A quote price | microprice ± credit | The credit is at most a few cents to dollars | 32 bits, signed |

---

## 4. Where the memory goes

The memories Bambu built (from the starter's generated Verilog):

| Memory | Size | What it is |
|---|---|---|
| One 64-bit-wide block RAM | **200,788 bytes** | **The entire `MarketMaker` object**: the order table (16 KB), both ladders (2 × 88 KB), the quote history (~8 KB), and every scalar member (`top_`, both quotes, position, cash, flags) |
| One 64-bit-wide block RAM | 272 bytes | The `OrderEntrySession` (the 4 packets being sent) |
| One read-only memory | 256 bytes | A lookup table for the soft-float code |
| One distributed RAM | 64 bytes | `top.cpp`'s local `bytes[64]` copy of the message |

After steps 2–3 (history gone, ladders narrowed to 32 bits) the same single memory is still there, at 104,556 bytes. Step 6 splits it.

**Why it matters:**
1. **One port.** `--channels-type=MEM_ACC_11` gives each memory one port. Every member access, even reading `top_.bid_price`, is a memory access through the same single port, one at a time.
2. **A slow clock.** A 104 KB memory is built from many block RAMs, and its output passes through a wide multiplexer. Step 4's critical path starts exactly there: 5.83 ns for the block RAM to output, then a chain of block-RAM output multiplexers, then 5.87 ns of routing across the chip (`pnr.log`, critical path report).
3. **The first event.** The constructor clears the whole object word by word: most of the first event's 36,848 cycles.

---

## 5. Where the cycles go

**The clue:** in the starter, a timer tick takes 968–1,032 cycles on average, almost as many as a market data message (1,011–1,079), although a timer runs none of `Requote`. Moving the cold path to software (step 1) makes timers a flat 907 cycles: they now do almost nothing, so **~900 cycles is a fixed cost of every event**.

**What every event does** ([top.cpp](../design/top.cpp), starter):

| Code | Accesses | When |
|---|---|---|
| `for (i < 64) bytes[i] = message[i];` | 64 bus reads + 64 RAM writes | Every event, timers included |
| `for (i < 4) for (j < 64) orders[i][j] = session.sent[i].data[j];` | 256 RAM reads + 256 bus writes | Every event, even with no order sent |
| `order_sizes[i] = …` and the 5 status outputs | 9 bus writes | Every event |

That is about 330 bus accesses and 320 internal RAM accesses per event, roughly 2–3 cycles each. **Confirmed:** copying only the bytes actually used (step 5) takes a timer from 904 to 30 cycles and basic's market data from 1,006 to 247.

**The rest of the cycles** are the actual work: decoding the message one byte per access, `Book::Apply`, `Requote` (the microprice division was 24–27 cycles in `__divdi3`, per `bambu.log`), and encoding the orders one byte per access.

---

## 6. What it means for the changes

| Problem | Change | Step |
|---|---|---|
| Soft-float in hardware | Move the volatility, credit and loss limit to `software/` | 1 |
| Tables and code that never affect an order | Remove the quote history and its reconciliation | 2 |
| 64-bit arithmetic everywhere | Narrow to the widths the bounds above allow | 3 |
| A 64-bit Newton–Raphson division (28 multiplier units) for a quotient below 2²¹ | A 21-step shift-and-subtract division, no multipliers | 4 |
| ~900 cycles of copying per event | Copy only the bytes the event uses | 5 |
| One memory for the whole object (200 KB; 104 KB after steps 2–3) | The book's three tables as separate (`static`) variables | 6 |
| Byte-at-a-time bus accesses on a 64-bit bus | Read the message and write the orders as 64-bit words | 7, 8 |

Each change, with its measurements, is in [04-changes.md](04-changes.md).
