# Write-up: reference text

*Written 2026-11-28. Previous: [04-changes.md](04-changes.md).*

This is **reference material** for writing your own write-up, the same approach as Assignment 2's [notes/08](../../assignment02/notes/08-writeup-reference.md). The assignment says the final one-page write-up must be written by you. Every number below comes from [04-changes.md](04-changes.md), and through it from `notes/data/`.

The prompt (`docs/write-up.tex`): **"Describe the changes you made and discuss the impact those changes had on resource usage and latency."** One page, self-contained; an optional appendix may support it but not replace it; the AI-use statement goes on its own page first.

## Contents

1. [Facts sheet](#1-facts-sheet)
2. [One-page version](#2-one-page-version)
3. [Trims and optional additions](#3-trims-and-optional-additions)
4. [Appendix: the table of every step](#4-appendix-the-table-of-every-step)
5. [AI-use statement: the facts to include](#5-ai-use-statement-the-facts-to-include)
6. [Checklist before submitting](#6-checklist-before-submitting)

---

## 1. Facts sheet

### Start and finish

All on this repo: the starter from tag `starter`, the final from tag `step-10-unroll-order-copy`. Cycles from `make verify-rtl` (mean over every event of that kind in all 7 scenarios, and the worst single event); resources and clock from `make timing`; **latency = cycles × minimum clock period, calculated**.

| | Starter | Final | Source |
|---|---|---|---|
| Multipliers (MULT18X18D, of 156) | **313 (200%)**: does not fit | **28 (17%)** | 04 §1 |
| Logic cells (of 83,640) | 72,057 (86%) | 25,012 (29%) | 04 §1 |
| Flip-flops (of 83,640) | 31,870 (38%) | 10,016 (11%) | 04 §1 |
| Block RAM (of 208) | 122 (58%) | 64 (30%) | 04 §1 |
| Max clock | none (place and route fails) | **31.48 MHz** (31.77 ns: 6.07 logic + 25.70 routing) | 04 §1, §12 |
| Market data, mean / worst | 1,048 / 1,247 cycles | **88 / 182 cycles** | 04 §1 |
| Execution reports, mean / worst | 1,036 / 1,150 cycles | 80 / 136 cycles | 04 §1 |
| Timer ticks, mean | 1,005 cycles | 29 cycles | 04 §1 |
| First event (includes start-up) | 36,848 cycles | 90 cycles | 04 §1 |
| Market data latency, mean / worst | — (first design that fits, step 4: 36.5 / 42.2 µs) | **2.80 / 5.78 µs** | 04 §1 |
| Execution report latency, mean / worst | — | 2.54 / 4.32 µs | 80 × 31.77 ns, 136 × 31.77 ns |
| `make verify`, `make verify-rtl` | 7 / 7 PASS | 7 / 7 PASS, on every one of the 10 steps | 04 header |

### Each change: what it did and why it worked

| Step | Change | Mechanism | Effect |
|---|---|---|---|
| 1 | Cold path (volatility, credit, loss limit) to `software/` | `double`, `log`, `sqrt` become soft-float hardware (integer logic and multipliers). The credit was recomputed on every message from values that only change on a timer, so computing it once per tick in software gives identical orders; the chip keeps it in a register (starts at 100, Assignment 1's credit with no volatility) | Multipliers 313 → 212; logic 86% → 60% |
| 2 | Remove the quote history and its reconciliation | They only wrote to the decision log, which the HLS port already made a no-op | First event 36,846 → 28,108 cycles; block RAM 108 → 100 |
| 3 | Narrow the integer arithmetic | The ECP5's multipliers are 18 × 18 bits; a 64-bit multiply needs several, and every 64-bit `/ 100` is compiled as a multiply by a "magic" reciprocal. Prices < $110 < 2²¹ and a level ≤ 1,024 orders × 10⁶ shares < 2³², so 32 bits are exact | Multipliers 212 → 132 (under 156), block RAM → 56, **but place and route does not converge** (stopped after 2,080 s of routing, 145,308 wires still overused) |
| 4 | Multiplier-free division in `CalcMicroprice` | Bambu's default 64-bit division is Newton–Raphson, built from 28 multiplier units (their dense block blocked routing). The microprice lies between bid and ask, < 2²¹, so a 21-step shift-and-subtract division is exact | **Fits and routes:** 31 multipliers, 27.33 MHz, 36.5 µs. (Bambu's `--hls-div=as` was measured: almost the same, 42 units and 1,009 against 1,006 cycles for basic) |
| 5 | Copy only the bytes each event uses | `top.cpp` copied 64 message bytes in and 4 × 64 order bytes out on **every** event, one bus access per byte: ~900 of the ~1,000 cycles. Clue: timers took ~900 cycles too, without running any strategy code | Market data 997 → 233 cycles, timers 904 → 31; **36.5 → 7.9 µs** |
| 6 | The book's three tables as `static` members | Bambu stores each variable as one memory: the whole `MarketMaker` was one 104 KB block RAM behind one port, cleared word by word at start-up. Static tables are separate memories, zeroed when the chip is configured | First event 27,292 → 168 cycles |
| 7 | Read the message as 64-bit words | The bus is 64 bits wide but was used a byte at a time. Eight word reads in a fully unrolled loop, so the words live in registers and decoding a field is wiring (shifts). A first try with `memcpy` was **slower** (Bambu turned it into a byte-copy routine) | Market data 237 → 159 cycles; 5.5 µs |
| 8 | Write the orders as 64-bit words | The mirror image: an EnterOrder was 25 byte stores, 25 byte reads and 25 bus writes; now 4 word writes | Market data 159 → 100 cycles, **worst 576 → 198**; 3.3 µs |
| 9 | Bambu's clock period 10 → 20 ns (one Makefile line; the rules allow changing Bambu's options) | Bambu schedules with a faster AMD chip's timing, so the ECP5's period stays near 33 ns either way. A longer period lets Bambu chain more operations into each state: fewer cycles, at the same clock. Over 4 placements each, 10 ns gives 28.92–30.50 MHz and 20 ns 28.72–30.04: the same within the ±5% placement noise. 5 ns: same clock, 57% more cycles. 30 ns: logic becomes the critical path (18 ns) and the clock drops to 26 MHz | 100 → 88 cycles; logic 34% → 29%; 2.95 µs |
| 10 | Unroll the order-copy loop | Fixed 4-word loop (the largest order is 29 bytes) with a guard. Cycles unchanged; the critical path (state machine → shared memory bus → a ladder's block RAM) is 1.7 ns shorter. Over 4 placements: 30.80–31.84 MHz against 28.72–30.04, **no overlap**. Likely mechanism (not traced gate by gate): constant bus addresses instead of loop-counter arithmetic | 29.85 → 31.48 MHz; **2.95 → 2.80 µs** |

### What didn't help (measured)

| Tried | Result |
|---|---|
| Inlining `Requote` and `Book::Reduce` (spending area for speed) | −3% mean cycles, worst case +4 cycles, 23 → 35 multiplier units |
| `--do-not-chain-memories` (registering every block-RAM read) | Faster clock (33.4 MHz at 10 ns, 31.4 at 20 ns) but 18–24% more cycles: slower overall |
| Pipelining the division (Bambu `--pipelining`, II = 1) | Same cycles (it's called once per event; pipelining raises throughput, not one call's latency), slower clock (28.5 MHz) |
| Pipelining the ladder scan | Bambu fails: the scan decides whether to continue from the value it just read (control feedback) |
| Retiming in synthesis (Yosys `-dff`) | 29.97 MHz against 29.85: no gain. It reshaped the critical path (11.3 ns logic instead of 5.6) but the wiring stayed |

### What limits the design now

- **The clock:** the critical path is wire, 25.70 of 31.77 ns. It runs from the main state machine over Bambu's **shared memory bus** to a ladder's block RAM. Bambu connects every memory and every function to one bus, because it can't prove at compile time which memory a pointer points into (`bambu.log`: "Spec accesses data having an address unknown at compile time").
- **The cycles:** the state machine runs Assignment 1's code step by step, one state at a time; block-RAM accesses (order table, ladders) are one per cycle per memory.
- **Against Assignment 2:** its hand-written pipeline sent an order after about 299 ns; this design takes about 2.8 µs. Expected: sequential C++ compiled to a state machine, with a clock set by a chip-wide bus, against a pipeline where every stage works in parallel.

---

## 2. One-page version

Write your own from this. **636 words** (`wc -w`). Your submitted Assignment 2 page held about 800 words at the same 11 pt and 1-inch margins (835 counting both prompt headings), so there is room for roughly 150 more: see section 3's additions. Check the PDF either way.

**Describe the changes you made and discuss the impact those changes had on resource usage and latency.**

The starter is Assignment 1's C++ compiled by Bambu. It sent the right orders but did not fit the ECP5: it needed 313 of the chip's 156 multipliers, and a market data message took about 1,050 cycles. I made one change at a time and kept each only if `make verify` and `make verify-rtl` still passed all seven scenarios, measuring cycles with `make verify-rtl` and resources and clock with `make timing`. Latency is cycles times the clock period.

First, area. Bambu's log and the generated Verilog showed where the multipliers came from. About a third was soft-float: the volatility and credit use `double`, `log` and `sqrt`, which become integer logic and multipliers in hardware. The credit only changes on a timer tick, so I moved this cold path into `software/`, which computes it once per tick and passes it in; the orders are identical. That took multipliers from 313 to 212. The rest came from 64-bit integer arithmetic: every division by 100 is compiled as a multiply by a reciprocal, and a 64-bit multiply needs several 18 × 18 multipliers. Prices are below $110 and a price level holds at most about 10⁹ shares, so I narrowed the arithmetic to 32 bits, which is exact in that range: 212 to 132 multipliers. That fitted on paper but did not route, because Bambu builds the microprice's 64-bit division from 28 multiplier units. The microprice lies between the bid and the ask, so its quotient has at most 21 bits, and a 21-step shift-and-subtract division is exact with no multipliers. The design then fitted, with 31 multipliers at 27.3 MHz, so a market data message took about 36.5 µs.

Then latency. Timer ticks took about 900 cycles although they run no strategy code. The reason was that `top.cpp` copied all 64 message bytes in and all four 64-byte orders out on every event, one bus access per byte. Copying only the bytes actually used took market data from 997 to 233 cycles, about 7.9 µs. Bambu had also put the whole market maker object into one 104 KB block RAM behind a single port, cleared word by word on the first event; making the book's three tables static gave each its own memory and took the first event from 27,292 to 168 cycles. The memory bus is 64 bits wide, so I read the message and wrote the orders as 64-bit words instead of bytes, which brought market data to 100 cycles and the worst case from 576 to 198. My first attempt with `memcpy` was slower, because Bambu turned it into a byte-copy routine. Bambu's clock period was the last setting. It schedules with a faster AMD chip's timing, so the real period stayed near 33 ns, but at 20 ns instead of 10 it chains more work into each state: 88 cycles at the same clock, within the ±5% I measured across four placements. Finally, unrolling the order-copy loop kept the cycles the same but raised the clock from 29.85 to 31.48 MHz, with no overlap across four placements of each.

The final design uses 28 multipliers (17%), 29% of the logic and 30% of the block RAM, and runs at 31.48 MHz. Market data takes 88 cycles on average and 182 at worst, about 2.8 µs and 5.8 µs; execution reports take about 2.5 µs. That is about thirteen times faster than the first version that fitted. Pipelining Bambu's functions, retiming in synthesis and inlining did not help. The clock is now limited by wiring, about 26 of its 32 ns, on the shared bus that connects the state machine to every memory. It is still about ten times slower than my hand-written Assignment 2 pipeline (about 300 ns), because the C++ runs step by step as a state machine rather than as parallel stages.

*(636 words. Check the length in the compiled PDF.)*

---

## 3. Trims and optional additions

**If it spills onto a second page, cut in this order** (each is about 20–40 words):
1. The `memcpy` sentence.
2. "execution reports take about 2.5 µs".
3. The first-event sentence (static tables). Keep it in the appendix table.
4. The Assignment 2 comparison in the last paragraph.

**If there's room, worth adding:**
- How you know the narrowing is exact: the exchange rejects any order above 1,000,000 shares for every participant, and order refs are below 1,024 (design.pdf Table 1).
- That Bambu's own `--hls-div=as` division was almost as good (measured): the gain was avoiding Newton–Raphson.
- That the clock-period change is the one line changed outside `design/` and `software/`, and the rules allow it.

---

## 4. Appendix: the table of every step

The template allows an appendix that doesn't count against the page. This table is the measured data; it's fine to use as is, or rebuild it yourself. LaTeX for `docs/write-up.tex`, after `\section*{Appendix}`:

```latex
\subsection*{Measurements after each change}
Cycles from \texttt{make verify-rtl}: mean over every event in all seven scenarios, and the worst event.
Resources and clock from \texttt{make timing}. Latency = cycles $\times$ minimum clock period (calculated).
Each step is a git tag in the submitted repository.

\medskip
\noindent\resizebox{\textwidth}{!}{%
\begin{tabular}{llrrrrrrr}
\hline
 & Change & Mult. & Logic & BRAM & MHz & MD cycles & First event & MD latency \\
 & & (of 156) & (\%) & (of 208) & & mean / worst & (cycles) & mean / worst \\
\hline
-- & Starter & 313 & 86 & 122 & -- & 1048 / 1247 & 36848 & doesn't fit \\
1 & Cold path in software & 212 & 60 & 108 & -- & 1026 / 1213 & 36846 & doesn't fit \\
2 & No quote history & 212 & 55 & 100 & -- & 1022 / 1187 & 28108 & doesn't fit \\
3 & Narrow arithmetic & 132 & 49 & 56 & no route & 1007 / 1163 & 28105 & -- \\
4 & Division without multipliers & 31 & 45 & 56 & 27.33 & 997 / 1152 & 28105 & 36.5 / 42.2 $\mu$s \\
5 & Copy only bytes used & 31 & 45 & 56 & 29.44 & 233 / 646 & 27292 & 7.9 / 21.9 $\mu$s \\
6 & Tables in own memories & 32 & 42 & 64 & 29.65 & 237 / 653 & 168 & 8.0 / 22.0 $\mu$s \\
7 & Message read as words & 28 & 42 & 64 & 29.09 & 159 / 576 & 91 & 5.5 / 19.8 $\mu$s \\
8 & Orders written as words & 28 & 34 & 64 & 30.40 & 100 / 198 & 91 & 3.3 / 6.5 $\mu$s \\
9 & Bambu clock period 20 ns & 28 & 29 & 64 & 29.85 & 88 / 182 & 90 & 2.95 / 6.10 $\mu$s \\
10 & Order copy unrolled & 28 & 29 & 64 & 31.48 & 88 / 182 & 90 & 2.80 / 5.78 $\mu$s \\
\hline
\end{tabular}}
```

`\resizebox` needs `\usepackage{graphicx}` in the preamble. Adding a package doesn't change the font size, margins or structure, which the template says not to change; still, check that you're comfortable with it, or drop the `\resizebox{…}{…}{…}` wrapper and shorten the "Change" column instead.

Other appendix subsections worth considering (your choice, your words): "Clock period and placement noise" (the table in 04 §10), "What didn't help" (section 1 above).

---

## 5. AI-use statement: the facts to include

The statement must be in your own words. These are the facts of how this assignment was done, so it is accurate:

- **Tool:** Claude Code (Claude Opus 5.5), in VS Code.
- **Setup:** Claude found the way to run Bambu on this Mac (an x86-64 Linux container under Rosetta) and the fix for unpacking it.
- **Diagnosis:** Claude read Bambu's log, the generated Verilog and the timing reports, and found where the multipliers, the memory and the cycles went.
- **Code:**
  - Claude proposed every change and built and measured it first on a scratch copy;
  - Claude gave each change in the chat with its file and lines, and **you pasted every change into the files yourself** (Claude did not edit the code files);
  - you ran `make verify`, `make hls`, `make verify-rtl` and `make timing` in your own terminal for every step, and Claude checked your files and results against the measured ones.
- **Decisions you made:** to do it step by step with every number measured; to change the clock period to 20 ns in the Makefile; to try the lecture-10 ideas (pipelining, unrolling, retiming) as separate experiments; to adopt the unrolling as step 10.
- **Lecture 10:** Claude compared the approach with the TA's advice from the transcript.
- **Notes and git:** Claude wrote the notes in `notes/` and the raw data in `notes/data/`, and made the commits and tags, each with your approval.
- **Write-up:** Claude wrote this reference text with sourced numbers; you wrote the submitted text yourself, and Claude reviewed it for facts and wording.
- **Collaboration with classmates:** fill in yourself (Assignment 2's said you discussed general expectations, not the solution).

---

## 6. Checklist before submitting

- [ ] `\studentname{Parva Shaileshkumar Patel}` and `\netid{psp8502}`, as in Assignment 2 (the template has `Your Name` and `abc1234`).
- [ ] Font size, margins and structure unchanged.
- [ ] The AI-use statement on its own page; the write-up page **fits on one page** and stands on its own without the appendix.
- [ ] Every number matches section 1 (and [04-changes.md](04-changes.md)).
- [ ] The Makefile change (`HLS_CLOCK_PERIOD ?= 20`) mentioned in the write-up or appendix.
- [ ] Compiled on Overleaf; the PDF committed with the `.tex`.
- [x] The final clean check passed (`make clean`, then all four targets on an export of the final commit): 7/7, 7/7, 31.48 MHz, 2026-11-29.
- [ ] Where and in what form to submit: check the course page (Assignment 2: `psp8502_writeup.pdf` and `assignment02-psp8502.zip`).
