# Interview prep: questions, answers, doubts

*Started 2026-11-30. Previous: [05-writeup-reference.md](05-writeup-reference.md).*

One question at a time, in step order: why / how / why-not for each step. **Status:** ✅ answered well · 🟡 partly · ❌ wrong or skipped (redo in a second round) · 🔁 answered by Claude (redo in your own words).

---

## Q1. Big picture 🔁

**Q:** In 2–3 sentences: what does the hardware do when an event arrives, and what two problems did the starter have?

**Model answer:** The chip is the market maker's hot path. Each call gets one event: a market data message, an execution report, or a timer tick (which since step 1 also brings `credit` and `halt` from software). It decodes the bytes, updates the order book, recomputes best bid/ask and the microprice, decides how to requote, and writes up to a few orders (add / cancel / replace). The starter's two problems: it **didn't fit** the ECP5 (313 of 156 multipliers, 200%), and it was **slow** (~1,048 cycles mean per market data event, mostly byte copying; the timer took ~1,005 cycles while doing almost nothing). I made it fit first, then cut latency = cycles × minimum clock period: market data ≈ 36.5 µs at the first fitting version (step 4) → ≈ 2.8 µs final (calculated).

### Doubt: how do we know the starter took ~1,000 cycles if it didn't fit on the chip?

The two numbers come from two different tools, and only one of them needs the chip:

| | `make verify-rtl` | `make timing` |
|---|---|---|
| What it runs | Verilator: simulates the generated Verilog, clock tick by clock tick | Yosys + nextpnr: maps the Verilog onto the ECP5's real cells and wires |
| Needs the design to fit? | **No.** It's software running the circuit's logic; no chip involved | **Yes.** If it needs more cells than the chip has, it stops ("does not fit") |
| Gives | **Cycles** per event (what the state machine does) | **Clock period** (how long one cycle takes on the real chip), resources |

So for the starter we had **cycles but no period**: 1,048 cycles is real, but "how many µs" is unknown, because there's no placed design to time. That's why the latency column in [04-changes.md](04-changes.md) shows "—" for the starter and steps 1–3, and the first latency (≈ 36.5 µs) appears only at step 4, the first version that fits and routes.

Analogy: verify-rtl counts *how many steps* a recipe has; timing measures *how long one step takes in this kitchen*. You can count the steps even if the recipe needs a bigger oven than you own.

**Interview line:** "Cycles are a property of the generated state machine, so Verilator counts them whether or not the design fits. Only the clock period needs place-and-route, so latency in ns exists only from step 4."

---

## Q2. Step 1, why move the volatility / credit / loss limit to software? 🟡

**Your answer (2026-11-30):** Volatility runs on every timer tick, so it moved off the hot path to the cold path / software, as in Assignment 2. Credit is fixed between timers and derived from volatility, so it moved too; the loss limit is similar. Done to avoid division on the chip and save area, the most intuitive way to fit.

**What was right:** they run only on the timer, and credit stays constant between timer ticks, so they're cold-path work; moving them saves area.

**What to fix:**
- **The saving was floating point as a whole, not just a division.** The starter's `pricing.h` uses `double` for `std::log(new_mid / last_mid_)` (a floating-point division *and* a log), the EWMA multiplies, `std::sqrt`, a multiply by the mid, and `std::ceil`. The ECP5 has no floating-point hardware, so Bambu builds each `double` operation out of integer pieces ("soft-float"), and the multiplies inside them use many MULT18X18D blocks. Measured: **313 → 212 multipliers** (101 fewer). The remaining division (`__divdi3`, in the microprice) was removed later, in step 4.
- **The correctness reason was missing:** the outputs are unchanged. Credit and halt only change on a timer, and `top.h` (which we may not change) already takes `credit` and `halt` as inputs on the timer event; the hardware just stores them (`credit_`, `LatchLossLimit()`). `make verify` and `make verify-rtl` still pass 7/7, so it's the same behaviour.
- **Why the assignment allows it:** it says the cold path may move to `software/`; only the hot path (market data, execution reports) must be in hardware.

**Interview line:** "The volatility, credit and loss limit only change on a timer, so they're cold path. They used double-precision maths, which the FPGA has to build from integer multipliers, so moving them into software cut multipliers from 313 to 212, and the outputs are identical because top.h already passes credit and halt in on the timer."

**Doubt: is "the cold path move" step 1 only, or steps 1–3?** Only **step 1**. Steps 2–4 are further area cuts on the hardware itself: step 2 deletes the quote history, step 3 narrows 64-bit integers to 32-bit, step 4 replaces the division. Steps 1–4 together make it fit.

---

## Q3. Step 1, why not keep volatility on the chip in fixed-point? 🟡

**Your answer:** log and sqrt need lookup tables, too much area.

**Right, but only one of three reasons.** The full answer:
1. **Area or cycles.** In integers, `log` and `sqrt` need either a lookup table (block RAM or logic) or an iterative algorithm (Newton's method, CORDIC, digit-by-digit). That costs area or many cycles, and it's still hardware sitting there for something that runs once per timer tick.
2. **Exactness, the risk.** `make verify` and `make verify-rtl` compare our orders with the golden reference. The credit is `ceil(2 · sqrt(var) · mid)`, so a fixed-point approximation that is off by one price unit changes the quotes, and the check fails. Matching `double` rounding exactly in fixed point is hard. Software keeps the exact `double` maths, so the outputs match.
3. **No reward.** The assignment measures **hot-path** latency (market data, execution reports). The timer isn't on it, so making the volatility fast in hardware improves nothing that's scored. And the assignment explicitly allows moving the cold path to `software/`.

**Honesty note:** we never built a fixed-point version, so there's no measured number for it. Say "I didn't build it, because…", not "it would have cost N multipliers".

**Interview line:** "Fixed-point log and sqrt would need tables or iterative hardware, risk rounding differently from the double reference and fail verify, and speed up only the timer, which isn't on the measured hot path; the assignment lets the cold path go to software, so that was simpler, exact and smaller."

---

## Q4. Step 2, why delete the quote history? 🔁

**Model answer:** In the starter, `OrderManager` kept a `QuoteHistory`: a fixed table of 256 `QuoteRecord`s (time, side, price, shares, token), with one record added in `SendQuote` for every quote sent. On each timer, `Reconcile` walked the new records and checked each was on the tick grid, standard size and positive. Its **only output** was `decisions_.Note(now, "RECONCILE mismatch")`, and in the HLS port the decision log does nothing (design.pdf Table 1). It never changed an order. So in hardware it was pure cost: a table to clear at start-up, a write on every quote, a loop on every timer. Deleting it leaves the orders identical (verify and verify-rtl 7/7) and saved **first event 36,846 → 28,108 cycles** (8,738 fewer: no table to zero), **logic cells 50,510 → 46,539 (60% → 55%)**, **block RAM 108 → 100**. Market data mean barely moved (1,026 → 1,022), because the per-quote write was small next to the ~900 cycles of byte copying.

**Why not move it to software instead (like step 1)?** The software only sees what `top.h` gives the cold path (status values on the timer), not the orders the chip sends, so it couldn't check them without changing `top.h`, which isn't allowed. And the check could never fail anyway: the hardware always sends a standard size and rounds prices to the tick.

### The analogy with Assignments 1 and 2

| | Assignment 1 (C++ on a CPU) | Assignment 2 (hand-written Verilog) | Assignment 3 (C++ → Bambu → Verilog) |
|---|---|---|---|
| The quote history | Critiqued as **decision #12, "bad, moderate"**: a `std::vector` that grows every order, reallocates and copies everything on the order path, and is never freed; "needed for end-of-day reconciliation", but nothing reads it at the end | **Not in the hardware at all**: the given RTL has no history; the FPGA just emits orders | Bambu turned the fixed 256-entry stand-in into real memory plus start-up clearing; **deleted** (step 2) |
| Volatility / credit / loss limit | C++ `OnTimer` (the cold path, in the same program) | **CPU cold path**: reads mid / position / cash from the FPGA, writes `credit` and `halt` registers | **`software/cold_path.cpp`** (step 1), sending `credit` and `halt` in on the timer: the same split as A2 |
| Lesson | Work that doesn't affect the trade shouldn't sit on the order path | The hardware does only the hot path; everything else stays on the CPU | Same lesson, but it also costs **area**: every line of C++ becomes hardware whether or not it matters |

**Interview line:** "The quote history only fed a reconciliation check whose sole output was a log line, and the log does nothing in hardware, so it never changed an order. I already flagged it in Assignment 1 as bad, and Assignment 2's hardware didn't have it. Removing it kept the orders identical and saved 8,738 start-up cycles, 5 points of logic and 8 block RAMs."

---

### Doubt: why did the first event take so many cycles, when in Assignment 2 it didn't?

**Because in C++ the state is created by a constructor, and Bambu turns that constructor into hardware that runs on the first call.**

- The starter's `top.cpp` keeps all state in function-local statics: `static app::MarketMaker market_maker(session, decisions, latency);` etc. C++ runs that constructor **the first time the function is called**, not before.
- The constructor gives every member its starting value, including the big zeroed tables (`orders_[kMaxOrderRefs]`, the two ladders, and before step 2 the 256-entry quote history). In the starter the whole `MarketMaker` was **one block RAM** (one memory = one port), so Bambu's hardware cleared it **one word per cycle**: most of the 36,848 cycles ([03-baseline.md](03-baseline.md) §… "The first event").
- How it shrank: step 2 removed the history (36,846 → 28,108), step 5 cut copying (→ 27,292), and **step 6** made the three tables separate `static` variables. Static storage is zero by definition, so Bambu writes their starting contents into the block RAMs' initial values (`.mem` files) and the **FPGA loads them when it's configured**, before any event: **27,292 → 168**. After step 7 it's 90, an ordinary event.

**Why Assignment 2 didn't have this:** in hand-written Verilog there's no constructor. Registers get their starting value from the reset signal (one cycle, all at once), and block RAMs get initial contents at configuration. Nothing runs a loop to clear memory at start-up.

**Related: why do A3's cycles vary per event at all?** A2's design was a fixed pipeline, so each message went through the same stages. Bambu builds a **state machine that follows the C++ control flow**: loops (the ladder scan in `RecomputeBest` when the best level empties, one word copied per order sent) and `if`s take different numbers of states depending on the data. Hence a mean and a worst case (88 / 182 for market data).

**Interview line:** "The first event ran the C++ constructor in hardware, clearing the whole object one word per cycle through one memory port. Making the tables separate statics let them start zeroed from the bitstream, so the first event went from 27,292 to 168 cycles; in hand-written RTL that's what reset and BRAM initial values do for free."

---

## Q5. Step 3, why do narrower numbers need fewer multipliers, and how do we know 32 bits is safe? 🔁

**Model answer.**

*Why narrower = fewer multipliers.*
- The ECP5's multiplier block (MULT18X18D) multiplies **18 × 18 bits**. A wider multiply is built from several blocks, like long multiplication in base 2¹⁸: the number of blocks grows with *both* widths, so a 64 × 64 multiply needs many blocks, a 32 × 32 far fewer.
- **Division by a constant is a multiply in disguise.** `price / 100` is compiled as "multiply by a magic reciprocal (≈ 2ⁿ/100), then shift right", because that's much cheaper than a real divider. At 64 bits, on Bambu's 32-bit-oriented target, each one needed a **pair** of units (33 × 32 and 32 × 32). `TickIndex` and `RoundToTick` divide by `kTickSize` = 100, and **inlining copies them into every call site**: 40 units in total.
- Plus three 64 × 64 multiplies: the microprice's two products and `shares * price` in `OnExecuted`.
- Narrowing the operands to 32 bits shrinks all of those: **212 → 132 multipliers, under the chip's 156.** Bonus: the ladders' entries halved, so **block RAM 100 → 56**.

*How we know 32 bits is safe (the bounds, from the rules, not guesses):*

| Value | Bound | Fits in |
|---|---|---|
| Price | positive, below `kMaxPrice` = 1,100,000 ($110), which the design already assumes | 21 bits |
| Shares at one level | ≤ 1,024 orders × 1,000,000 shares (the exchange rejects bigger orders from anyone) ≈ 1.0 × 10⁹ | 32 bits unsigned (< 4.29 × 10⁹) |
| Microprice products | 21-bit price × 32-bit size < 2⁵³, the sum fits | 64 bits (product kept 64-bit) |
| Quote price | microprice ± credit, signed so rounding works as before | 32 bits signed |

And the check: `make verify` / `make verify-rtl` 7/7, identical orders.

**Why not let Bambu narrow them itself?** It only narrows when it can *prove* the range from the code. These bounds come from the exchange's rules and the design's limits, which the code doesn't express; the types are where that knowledge goes.

**Trade-off:** correct only inside limits the design already assumed (prices < $110, refs < 1,024); outside them the starter was already wrong.

**The catch:** step 3 fit (132 of 156) but **didn't route**: after 2,080 s, 145,308 wires still overused. The 28-unit Newton–Raphson divider (`__divdi3`) was still there, a dense block of multipliers. That's why step 4 exists.

**Interview line:** "An ECP5 multiplier is 18 by 18, so a 64-bit multiply takes several, and every divide-by-100 is a multiply by a magic constant, copied into each inlined call. The values are bounded by the exchange's rules: prices under 2²¹, level sizes under 2³², so 32-bit types were exact and cut multipliers from 212 to 132."

---

## Q6. Step 4, the division (in progress)

### Doubt: is this the same as Assignment 2's microprice, where we avoided division?

**Same goal (no big divider on the hot path), different method.**

| | Assignment 2 (`rtl/pricing.sv`, given) | Assignment 3, step 4 (`DivideBelow2To21` in `pricing.h`) |
|---|---|---|
| Divides? | **No division at all.** Finds only the tick just below fair value by comparing `k × (bid + ask)` ≤ `S × bid size` for k = 1…15 (S = spread in ticks), in parallel | **Still divides**, exactly: long division in binary ("restoring division"), one compare-and-subtract per bit of the answer, 21 bits |
| Answer | Which tick fair value falls in (the quote = that tick ± credit) | The **exact** microprice, floored to $0.0001, as the C++ computes it |
| Limits | No quote if the spread is over 16 ticks | Any spread; the answer is < 2²¹ because it lies between bid and ask |
| Multipliers | The 15 multiples k × total (small constants) | **Zero**: only shifts, compares and subtracts |

**Why A3 couldn't just copy A2's trick:** `make verify` must match the A1 C++ golden reference **exactly**. That reference computes the exact microprice and then `RoundToTick(microprice − credit)`, and the credit (`ceil(2·σ·mid)`) is *not* a multiple of the tick. Knowing only which tick fair value falls in isn't enough to round `microprice − credit` the same way, and the 16-tick limit would change behaviour on wide spreads. So A3 kept the exact division and only changed *how* it's built. (We didn't build the A2-style version, so that's reasoning, not a measurement.)

**And the A2 notes said "a divider is ~32 subtract steps in a row, far slower"; why is it OK here?** (a) Only 21 steps, not 32 or 64, because the answer is a price < 2²¹. (b) In A2 everything had to fit one 33 ns stage of a pipeline; here Bambu spreads the steps over several states of its state machine. Measured: step 3 → 4, market data cycles **1,007 → 997** (no slower) and the design routes at 27.33 MHz.

---

### Q6 model answer 🔁

**(a) Why the starter's division took a 28-unit multiplier block.** Bambu's default for a 64-bit `/` is `__divdi3` built with **Newton–Raphson** (`--hls-div=NR`): it doesn't divide directly, it **guesses the reciprocal 1/d and refines it** with x ← x·(2 − d·x), each round two wide multiplies, then multiplies the dividend by the reciprocal and corrects. Every one of those is a 64-bit multiply built from 32 × 32 units: **28 units** in the Verilog. On the chip that dense knot of multipliers was also what stopped step 3 from routing.

**Why shift-and-subtract needs none.** It's school long division in binary: line the divisor up under the top bit (`divisor << bit`), if it fits subtract it and write a 1 in the answer, else a 0, then move one bit right. Only **shift, compare, subtract**: adders, no multipliers.

**(b) Why 21 steps are enough.** One step produces one bit of the answer. The answer is the microprice, a weighted average of bid and ask, so it lies between them, and prices are below `kMaxPrice` = 1,100,000 < 2²¹ = 2,097,152. So the answer has at most **21 bits** (bits 20 … 0). Exact whenever dividend < divisor × 2²¹, which that bound guarantees; and `divisor << 20` still fits in 64 bits because the divisor (total size) is < 2³³.

**Measured:** multiplier units in the Verilog 70 → 42; on the ECP5 **132 → 31** (19%); **routes in 16 minutes at 27.33 MHz**; and 10 cycles faster (1,007 → 997). First design that fits: latency ≈ 36.5 µs mean (calculated).

**Be ready for "why not just a Bambu flag?"** We measured Bambu's division options on step 3's plain `/`:

| Option | Multiplier units | Basic market data cycles |
|---|---|---|
| `NR` (default, Newton–Raphson) | 70 | 1,017 |
| `as` (Bambu's own shift-and-subtract) | **42** | 1,009 |
| `nr1` (non-restoring) | 40 | 1,056 |
| our `DivideBelow2To21` | 42 | 1,006 |

So honestly: **the gain comes from avoiding Newton–Raphson**, and `--hls-div=as` gets almost all of it; the 21-bit bound saves only ~3 cycles. We kept the code because the flag would change *every* division and lives in the Makefile outside `design/`, while the code keeps the choice and the reason it's exact next to the one division that needs it.

**Interview line:** "Bambu's default divider is Newton–Raphson, which refines a reciprocal with 64-bit multiplies, 28 multiplier units. The microprice is between bid and ask, so below 2²¹; long division needs one compare-and-subtract per quotient bit, so 21 steps, no multipliers. Multipliers went from 132 to 31 and it routed at 27.33 MHz. Bambu's `--hls-div=as` option gives nearly the same, which I measured; the win is avoiding Newton–Raphson."

---

## Q7. Step 5, where did a timer's ~904 cycles go, and what did step 5 change? 🔁

**The clue:** after step 1, a timer does almost nothing (stores `credit`, maybe latches halt), yet it took **904 cycles**, nearly as many as a market data message (~1,000). So ~900 cycles had to be a **fixed cost of every event**, not the trading work.

**Where they went** (starter `top.cpp`, on *every* event):

| Code | Accesses |
|---|---|
| `for (i < 64) bytes[i] = message[i];` copy the whole 64-byte message in, even for a timer (which has no message) | 64 bus reads + 64 RAM writes |
| `for (i < 4) for (j < 64) orders[i][j] = session.sent[i].data[j];` copy all 4 order slots × 64 bytes out, even when no order was sent | 256 RAM reads + 256 bus writes |
| `order_sizes` and the 5 status outputs | 9 bus writes |

About 330 bus accesses + 320 internal-memory accesses per event. In Bambu hardware **each memory access is at least a cycle** (one port, one access at a time; `message` and `orders` are pointer arguments, so they become memory buses), so ~2–3 cycles each → ~900 cycles.

**What step 5 changed** (`top.cpp` only): copy in **only `size` bytes** of the message, and **none for a timer**; copy out **only the `sent_count` orders actually sent**, each only its own `size` bytes. Safe because `top.h` says the caller reads only `*order_count` orders of `order_sizes[i]` bytes; the rest is never looked at. `make verify` / `verify-rtl` 7/7.

**Measured:** market data **997 → 233** cycles mean, timers **904 → 31**, execution reports 986 → 216; clock 27.33 → 29.44 MHz; **latency ≈ 36.5 → 7.9 µs** (calculated). The single biggest latency gain of all the steps (~4.3× in cycles).

**Why it was there:** a CPU copies 64 bytes in a few nanoseconds (wide loads, caches), so the C++ author never cared. In hardware every byte is a separate memory transaction. On an FPGA, how data moves often matters more than the arithmetic.

**Why not stop here?** Still one byte per access. The bus is 64 bits wide, which is what steps 7 and 8 exploit (read / write 8 bytes per access).

**Interview line:** "A timer that did nothing still took 904 cycles, so most of every event was fixed overhead: top.cpp copied all 64 message bytes in and all 4 × 64 order bytes out, one memory access per byte, on every event. Copying only the bytes actually used took market data from 997 to 233 cycles, about 36.5 to 7.9 µs."

---

## Q8. Step 6, why didn't separate memories make normal events faster, and what did it cost? 🔁

**What it was for:** the first event. Bambu makes **one memory per variable**. The `MarketMaker` was one object → one 104 KB block RAM behind one port, cleared by a constructor loop on the first call. As separate `static` variables, each table is its own memory, and static storage starts at zero, so the block RAMs come pre-zeroed from the chip's configuration: **first event 27,292 → 168**.

**Why normal events didn't speed up (233 → 237 cycles, about the same):**
1. **The hot path touches only a few table entries per event.** One order lookup by its ref, one ladder entry updated, occasionally a scan for the new best. Splitting the tables doesn't change how many accesses that is.
2. **They still can't run in parallel.** In principle separate memories allow simultaneous accesses, but the accesses depend on each other (find the order → then update its price level → then maybe rescan), and Bambu still hangs every memory on **one shared memory bus**, because it can't prove at compile time which memory a pointer points into (`bambu.log`: "Spec accesses data having an address unknown at compile time"). So they stay one after another.
3. The +4 cycles is a small scheduling difference; not traced.

**Why the clock didn't move (29.44 → 29.65 MHz, inside the ±5% placement noise):** at step 4 the critical path started at the big memory's output multiplexer (one 104 KB memory is built from many block RAMs, and choosing between them is a wide mux). By step 6 the critical path is already the **shared bus wiring**, which splitting the object doesn't shorten.

**What it cost / changed:**

| | Step 5 → 6 |
|---|---|
| Block RAM | 56 → **64** (each separate memory is rounded up to whole block RAMs) |
| Multipliers | 31 → 32 |
| Logic cells | 38,294 → **35,458** (fewer; likely the constructor's clearing loop and the big memory's mux, not traced) |
| Flip-flops | 15,877 → 14,946 |
| Design rule | Only one `Book` can exist (true of the design anyway) |

**Why not a Bambu option instead?** *Not tested.* `--memory-allocation-policy` only chooses block RAM vs external memory (per `--help`), not how an object is divided.

**Interview line:** "Bambu makes one memory per variable, so the whole MarketMaker was one block RAM that the constructor cleared word by word on the first event. Making the book's tables separate statics let them start zeroed from the bitstream: first event 27,292 to 168 cycles. Normal events didn't speed up because they touch only a few entries, in a dependent order, over one shared bus; it cost 8 more block RAMs."

---

## Q9. Steps 7 and 8, why do 64-bit words help, why did step 8 cut the worst case more, and why was `memcpy` slower? 🟡

**Your answer:** the bus is 64 bits, so we can transfer all 64 bits at once. **Right, that's the core of (a).** The rest:

**(a) in full.** `bambu.log` says "DATA bus bitsize: 64", but the code used it one byte per access, so 7 of every 8 bytes of bus width were wasted. An AddOrder message took **40 reads instead of 5**. The second half matters too: with a fully unrolled loop and constant indices, the 8 words sit in **registers**, not in a RAM, so every field extraction (`Load`: shift, mask, maybe OR in the next word) is just wiring, no memory access at all.

**(b) Why step 8 cut the worst case far more (576 → 198) than step 7 (653 → 576).**
- **Reading:** an event has **one** incoming message, at most 64 bytes, so the saving per event is bounded (~40 → 5 reads).
- **Writing:** an event can send **up to 4 orders**, and each byte was handled **three times**: `Encode` stored it into the session's packet RAM, `top.cpp` read it back, then wrote it over the bus. An EnterOrder = 25 stores + 25 reads + 25 bus writes. Step 8 builds each order's fields in **registers** (`Store`, the mirror of `Load`) and writes it out as **4 words**.
- The worst-case events are the ones that send several orders (e.g. requoting both sides), so they had the most byte traffic to lose.

**Measured:** step 7: market data 237 → **159**; step 8: 159 → **100**, worst 576 → **198**, 30.40 MHz, **latency ≈ 3.3 µs mean / 6.5 µs worst** (calculated).

**The `memcpy` trap (step 7's first attempt).** `memcpy(&words[w], message + 8*w, 8)` in a loop of `(size+7)/8` iterations made basic's market data **slower, 252 → 313 cycles**. Two reasons, from `bambu.log`:
1. Bambu doesn't treat `memcpy` as one 64-bit load; it **calls its own byte-copying routine**, `__internal_bambu_memcpy`: still byte by byte, plus call overhead.
2. The **variable trip count** meant Bambu couldn't give each word a fixed register, so it kept `words` in a **RAM**: an extra memory access per field.

**The fix:** read through a 64-bit pointer type marked `may_alias` (so the compiler allows reading a byte array as 64-bit words) in a **constant 8-iteration, fully unrolled** loop. Constant indices → registers. Trade-off: always reads 8 words even for a 27-byte message; the interface guarantees the 64 bytes exist.

**Lesson for the interview:** in HLS, the idiom that's fastest on a CPU (`memcpy`) can be the slowest in hardware; you have to write code whose structure Bambu can map to wires and registers, and check `bambu.log` and the cycle counts, not assume.

**Interview line:** "The bus is 64 bits but was used a byte at a time. Reading the message as eight 64-bit words in an unrolled loop keeps them in registers, so fields are just shifts: 237 to 159 cycles. Doing the same for orders mattered more, because each order byte was stored, read back and written out, and an event can send four orders: worst case 576 to 198. A plain memcpy was slower, because Bambu turns it into a byte-copy routine and keeps the buffer in RAM."

---

## Q10. Step 9, why does planning for a slower clock (20 ns) give lower latency, and why stop at 20? 🔁

**Two clocks, don't mix them up:**
- `HLS_CLOCK_PERIOD` is **Bambu's plan**: how much work it may put into one state (one cycle) of its state machine. It decides the **cycle count**.
- The **real** clock is what `make timing` measures on the ECP5 after place and route. It decides **ns per cycle**.

**Chaining:** putting several dependent operations in the same cycle (read a value → compare → choose a branch) instead of one per cycle. The longer Bambu thinks a cycle is, the more it chains, the fewer states.

**Why 10 ns was the wrong plan.** Bambu estimates delays with an AMD chip's timing model, faster than the ECP5. At its 10 ns plan the design really ran at ~33 ns per cycle (30.40 MHz). And that 33 ns wasn't set by the logic in each state: it was the **wire** from the state machine across Bambu's **shared memory bus** to a block RAM (27.74 of 32.93 ns routing at 5 ns). So every state had lots of unused time; Bambu was splitting work across cycles for no benefit.

**At 20 ns** Bambu chains more per state: **100 → 88 cycles**. The extra logic per state still fits under the bus wire delay, so the real clock stayed the same within noise (29.85 MHz; seeds 28.72–30.04, mean 29.60, vs 10 ns 28.92–30.50, mean 29.91). With the mean clocks: **3.34 µs → 2.97 µs, ~11% lower** (calculated). Bonus: fewer states, less logic: 34% → 29% of logic cells.

**Why not further (the sweep, step 8 code):**

| Plan | Cycles (MD mean) | Real clock | Latency mean (calc.) |
|---|---|---|---|
| 5 ns | 157 | 30.37 MHz (same! the bus wire dominates) | 5.2 µs, worse |
| 10 ns | 100 | 30.40 MHz | 3.3 µs |
| 15 ns | 94 | 29.51 MHz | 3.2 µs |
| **20 ns** | **88** | **29.85 MHz** | **2.95 µs, best** |
| 22 ns | 88 | not run (identical cycles) | — |
| 25 ns | 87 | 28.32 MHz | 3.07 µs |
| 30 ns | 85 | **25.96 MHz** (logic now 18.07 ns of the path) | 3.3 µs, worse |

Past 20 ns the cycles barely drop (88 → 85: little left to chain), but now the chained logic itself becomes the slowest path and the real clock falls. 20 ns is the sweet spot, *measured*, not guessed.

**The opposite, also measured:** turning chaining off (`--do-not-chain-memories`) gives the fastest clock (31.36 MHz at 20 ns) but 24% more cycles (109): 3.48 µs, worse.

**Noise discipline:** cycles are exact; the clock varies ±5% with placement seed. So the 10 → 20 gain is real because it comes from cycles (exact) while the clock is the same within noise.

**Rules:** the Makefile's `HLS_CLOCK_PERIOD ?= 20` is the only change outside `design/` and `software/`; the assignment allows changing Bambu's options.

**Interview line:** "HLS_CLOCK_PERIOD is Bambu's planning budget, not the real clock. At 10 ns Bambu split work into more states, but the real ECP5 clock was ~33 ns anyway, set by the wire to the shared memory bus. Planning for 20 ns let it chain more per state, 100 to 88 cycles, with the real clock unchanged within noise. I swept 5 to 30 ns: past 20 the logic itself becomes the critical path and the clock drops."

---

## Q11. Step 10, why did unrolling the order copy change the clock but not the cycles, and how do we know it's real? 🔁

**What changed** (`top.cpp`): the loop that writes each sent order out ran `(size + 7) / 8` times, a count known only at run time. Now it's a fixed **4-iteration loop with `#pragma unroll`** and a guard `if (w < (size + 7) / 8)`. The largest order (a Replace) is 29 bytes, so 4 words always suffice, and the guard keeps exactly the same writes as before.

**Why no fewer cycles (88 → 88, identical in all 7 scenarios).** Unrolling usually helps by letting independent operations run *at the same time*. Here they can't: each word is one block-RAM read (the packet) and one bus write (`orders`), and each memory allows **one access per cycle** (`MEM_ACC_11`, one port). So the copies stay one per cycle either way.

**Why the clock improved.** The critical path in both versions runs from the main state machine over the shared memory bus (`Mout_addr_ram` …) to a ladder's block-RAM input; the unrolled one is **1.7 ns shorter** (31.77 vs 33.50 ns). *Likely mechanism, not traced gate by gate:* in the loop, each write's bus address was **computed** (`8 * i + w`, with a trip count computed at run time), logic in front of the bus; unrolled, each write is its own state with a **constant offset**, so the logic driving the bus address is shallower. Note it's *not* a smaller state machine: it's slightly *larger* (246 states vs 231, 7,567 vs 7,305 flip-flops in `bambu.log`; +105 logic cells, +89 flip-flops on the chip).

**Why it's not placement luck.** One placement can move the clock ±5%, so we placed both netlists with 4 seeds:

| | Seeds' range | Mean |
|---|---|---|
| Step 9 (loop) | 28.72–30.04 MHz | 29.60 |
| Step 10 (unrolled) | 30.80–31.84 MHz | 31.36 |

**The ranges don't overlap**: the worst unrolled placement beats the best looped one. With the mean clocks: 88 / 29.60 MHz = 2.97 µs → 88 / 31.36 MHz = **2.81 µs, −5.6%** (calculated). Default seed: **31.48 MHz, 2.80 µs mean / 5.78 µs worst**.

**Where it came from:** lecture 10's ideas (pipelining, unrolling, retiming), each tried on its own branch. Only unrolling the order copy helped; pipelining and retiming didn't (Q12).

**Interview line:** "Unrolling the order-copy loop couldn't save cycles, because each word is one access to a single-port memory, one per cycle either way. But it made each write's bus address a constant instead of loop arithmetic, which shortened the critical path into the shared bus by 1.7 ns: 29.85 to 31.48 MHz. Over four placement seeds the ranges don't overlap, so it's real: about 5.6% lower latency."

---

## Q12. What didn't work: pipelining, retiming, inlining 🔁

All tried on scratch branches from `step-9-clock-20ns`, never merged; raw data in `notes/data/exp-*`.

**Pipelining: wrong kind of problem.**
- Pipelining raises **throughput** (start a new item every cycle while earlier ones are still in flight). Our block handles **one event per call**, and the testbench waits for `done` before sending the next, so there's no stream of items to overlap. It cannot shorten the **latency** of one event, which is what's scored.
- Bambu 2024.10 has no loop-pipelining pragma; it pipelines whole functions (`--pipelining=<function>`). So we made the division and the ladder scan their own functions (variant A: 2–5 cycles *slower* from the call handshake alone) and pipelined them:
  - **Division (B):** cycles identical to A (one division per event: throughput doesn't help), and the clock got **slower**, 28.50 MHz, with 16.48 ns of logic on the critical path (final design: 5.57): Bambu sized the stages for its faster AMD timing. 3.09 µs, worse.
  - **Ladder scan (C):** **Bambu crashed** ("This point should never be reached … Please report bugs"). The scan decides whether to continue from the value it just read from block RAM: the "control feedback" lecture 10 describes, which pipelining can't remove.

**Retiming: wrong kind of delay.**
- Retiming moves registers across logic to balance the stages. It only helps if the slow path is **logic**. Ours is mostly **wire**: 27.93 of 33.50 ns is routing to the shared memory bus.
- 1st try, `synth_ecp5 -retime`: identical results, which made us check: Yosys 0.70's `synth_ecp5` is a wrapper for `synth_lattice`, which **has no `-retime`**; the flag was silently ignored. *Not a result.*
- 2nd try, `-dff` (ABC9 optimising across flip-flops): it really ran (957 s instead of ~2 min, the path's shape changed to 11.28 ns logic + 22.09 ns routing), but the total barely moved: **29.97 vs 29.85 MHz, inside the noise**. Also not submittable: the synthesis command lives in the Makefile, not a Bambu option.

**Inlining: area for ~nothing.**
- Bambu's own inline options (`inline-max-cost`, `--inline-fname`): **no effect**, it kept `Requote` and `Book::Reduce` separate.
- Forcing it in C++ (`__attribute__((always_inline))`): market data mean 100 → 97 (−3%), but **worst 198 → 202** (+4), multiplier units **23 → 35**, plus two new compiler warnings. Lecture 10 says spend area for speed, but here the gain was small and the worst case got worse.

**Also identical:** `#pragma unroll` on the 21-step division loop (the compiler already unrolls a fixed 21-step loop).

**The common thread:** after step 9 the latency is set by **memory accesses in sequence over one shared bus**, and the clock by the **wire** to that bus. Pipelining (throughput), retiming (logic balance) and inlining (call overhead) each target something else. What would help next is changing the memory structure, e.g. getting Bambu to give each table a private port instead of the shared bus. *Not attempted.*

**Interview line:** "I tried all three of lecture 10's ideas. Pipelining raises throughput, but the block handles one event at a time, so the divider's cycles were identical and its clock got worse; pipelining the ladder scan crashed Bambu, because the scan has control feedback. Retiming moves registers across logic, but our critical path is 83% wire to the shared memory bus, so -dff gave 29.97 against 29.85 MHz, noise. Only unrolling the order copy helped, by 5.6%."

---
