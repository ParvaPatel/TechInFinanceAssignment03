# Assignment 3: the plan

*Written 2026-11-28. Same approach as Assignment 2 ([../../assignment02/notes/00-plan.md](../../assignment02/notes/00-plan.md)) and Assignment 1 ([../../assignment01/notes/](../../assignment01/notes/)).*

## Contents

1. [Goal](#1-goal)
2. [What is different this time](#2-what-is-different-this-time)
3. [How understanding is built](#3-how-understanding-is-built)
4. [Git layout](#4-git-layout)
5. [The phases](#5-the-phases)
6. [Sessions and time](#6-sessions-and-time)
7. [Open items](#7-open-items)

---

## 1. Goal

Two goals, equally important:

1. **A working submission:**
   - `make verify` and `make verify-rtl` pass on all 7 scenarios;
   - `make timing` places and routes the design on the ECP5 (it fits);
   - hot-path latency (market data and execution reports) as low as we can get it, measured in nanoseconds;
   - the one-page write-up, an appendix with the measurements, and the AI-use statement.
2. **Being able to defend every part of it** in the interview. As in Assignments 1 and 2, the professor reads the write-up word by word and asks about each point:
   - where did you see it?
   - how did you find out?
   - why does it happen?
   - how does your change fix it?
   - why this and not something else?

---

## 2. What is different this time

| | Assignment 1 | Assignment 2 | Assignment 3 |
|---|---|---|---|
| What we change | `app/` C++: how it works, not what it does | 4 RTL modules, plus 1 module for the clock | Anything in `design/` and `software/`, except `design/top.h`. Open-ended |
| Where the hardware comes from | No hardware | Hand-written SystemVerilog | Bambu compiles our C++ into Verilog. No hand-written Verilog |
| The metric | Wall-clock latency | Clock above 30 MHz | First fit the chip, then latency = cycles × minimum clock period |
| Correctness check | `make verify` | `make test-holes`, `make verify` | `make verify` (the C++) and `make verify-rtl` (the generated Verilog) |
| Scenarios | 7 | 10 | Assignment 1's 7 |
| Runs on this Mac | Yes | Yes | **Bambu runs only on x86-64 Linux; this Mac is arm64.** See Phase 0 |
| Time per check | Seconds | `make timing` a few minutes | `verify` seconds, `hls` ~1 min, `verify-rtl` ~1 min, `timing` ~10 min and ~2 GB of memory |

**Where we start** (design.pdf §4.4, to be confirmed in Phase 0):

| | Starter | ECP5 has |
|---|---|---|
| Multipliers | 313 | 156 |
| Logic cells | 85 % | 100 % |
| Block RAM | 58 % | 100 % |
| Place and route | Fails | |
| Cycles per market data message | about 1,000 to 1,100 (worst about 1,250) | |
| Cycles for the first event | about 37,000 (it also clears every table) | |

The starter can't be given a latency in nanoseconds, because it doesn't fit, so it has no clock frequency. Its "before" numbers are cycles and resources needed.

---

## 3. How understanding is built

Assignment 2's four habits, unchanged:

1. **Decision cards** for every choice: what we did, why (the mechanism), evidence (a number and exactly where it came from), alternatives, trade-off, likely questions.
2. **Explain-back** at the end of each phase: you explain it without notes in 2–3 minutes, I ask 5 professor-style questions, anything shaky goes on the interview-prep list.
3. **Evidence, not claims.** Every number comes from a specific run or log, and the note says which. Calculated numbers (latency in ns = cycles × period) are labelled as calculated.
4. **Try the alternatives** on throwaway `exp-*` branches, so "why not X?" has a measured answer.

One more for this assignment:

5. **One change at a time, each measured.** The write-up must report the numbers "for the design you started from and the one you finished with, and for the changes that mattered along the way" (design.pdf §4.3). So every change gets a row in one results table:

   | Step | Tag | Multipliers | Logic cells | Flip-flops | Block RAM | Max MHz | MD cycles (mean / worst) | ER cycles (mean / worst) | First event cycles | MD latency (ns, calculated) |
   |---|---|---|---|---|---|---|---|---|---|---|

Working rules, from Assignment 2:
- I give every code change in the chat, with the file and lines; you paste it in yourself.
- I write and update the `notes/` files.
- I ask before every commit and push.
- No `#` comments inside shell commands.

---

## 4. Git layout

The Assignment 1 and 2 layout was one branch per fix, all from the same baseline. That worked because the fixes were independent alternatives. Here the changes build on each other: the design has to fit before latency can be measured in ns. So:

| Branch or tag | Holds | Rule |
|---|---|---|
| `main` | Starter, then each change in order, notes, write-up | One change per commit. Code commits and notes commits kept separate |
| tag `starter` | The code as handed out | The "before" numbers come from here |
| tags `step-N-<name>` | Each measured step, e.g. `step-1-cold-path` | Each row of the results table names its tag, so every number can be reproduced |
| `exp-*` | Experiments and rejected alternatives | Never merged. Their results go in the notes |

`.DS_Store` goes in `.git/info/exclude`, not in `.gitignore`, so no course file changes.

---

## 5. The phases

### Phase 0: Setup (1–3 h) → `notes/02-build-setup.md`

1. **Git:** `git init`, import the starter, tag `starter`, create the GitHub repo and push (asking first).
2. **An x86-64 Linux machine for Bambu.** The options:

   | Option | How | For | Against |
   |---|---|---|---|
   | **A. Docker Desktop, amd64 container** (try first) | A `debian:12` image for `linux/amd64`, run under Rosetta; the project folder shared into it | Already installed and running. Matches the environment the course tested (Debian 12, GCC 12). Free | Bambu under Rosetta is untested. Emulation is slower. Docker's VM has 8 GB (enough for `make timing`'s ~2 GB) |
   | B. A remote x86-64 Linux machine (NYU server or a cloud VM) | `ssh`, and `git` to move the code | Native speed, nothing emulated | Account and setup; the code lives in two places |
   | C. Full x86 emulation (UTM / QEMU) | | | Very slow; `make timing` could take hours. Not recommended |

   **Chosen: A** (2026-11-28). First test passed: `docker run --rm --platform linux/amd64 debian:12 uname -m` printed `x86_64`, and the CPU shows as `VirtualApple`, i.e. Rosetta, not the much slower QEMU. Then `make tools` and `make hls` on the starter inside the container.
3. **Every `make` target runs in the container**, `make verify` included. One environment means `build/` never mixes Mac and Linux object files, and it matches what the course tested.
4. **Starting numbers**, each with its source:
   - `make verify`: should be 7 PASS;
   - `make hls`: how long it takes; `build/hls/bambu.log`;
   - `make verify-rtl`: cycles per event kind, mean and worst, per scenario, and the first event;
   - `make timing`: should fail to fit; record what it says the design needs.

**Done when:** all four targets run and the starting numbers match (or are compared with) design.pdf §4.4.

### Phase 1: Understand the design (2–3 h) → `notes/01-project-overview.md`

- **What changed from Assignments 1 and 2:**
  - the hot path is Assignment 1's C++, turned into hardware by a tool instead of written by hand;
  - one function call per event; the state lives in `static` objects (registers and RAM in hardware);
  - every pointer or array argument becomes a memory interface, one access at a time;
  - the cold path can be split off into `software/`, like Assignment 2's register bank.
- **HLS terms, each defined with an example from this code:** high-level synthesis; scheduling; state machine and datapath; a state = a clock cycle; chaining operations in one cycle; resource sharing (binding); loops rolled vs unrolled; loop pipelining; initiation interval; memory interface; soft-float; block RAM vs registers; Bambu's `--clock-period`. Plus Assignment 2's terms that come back: LUT, multiplier (DSP), max clock frequency, critical path.
- **The 21 `HLS port:` changes** (design.pdf Table 1): what each one does and why the tool needed it.
- **One market data message through `market_maker_top`**, function by function, marking what each step is likely to cost in hardware (measured in Phase 2).
- **The testbench:** how `testbench/rtl_board.h` drives the block and counts cycles.

**Explain-back:** walk one AddOrder through `market_maker_top`, saying what each line becomes in hardware.

### Phase 2: Diagnose the starting point (1.5–2.5 h) → `notes/03-baseline.md`

- **Where the multipliers go:** `bambu.log`, function by function (design.pdf points to it).
- **Where the logic cells and block RAM go:** the synthesis and place-and-route logs.
- **Where the cycles go:** which functions run for a market data message, and how many cycles each takes. The method is to be worked out: Bambu's own reports, or a Verilator waveform.
- **The first event's ~37,000 cycles:** which constructors clear which tables.
- **Candidates from reading the code.** These are hypotheses until measured:

  | Candidate | Why it might matter | What would show it |
  |---|---|---|
  | The cold path's `double`s become soft-float hardware (`VolatilityEstimator`, `CalcCredit`: `log`, `sqrt`, `ceil`) | A double multiply works on 53-bit numbers, which takes several 18×18 multiplier blocks. And `CalcCredit` runs in `Requote`, on every market data message, not only on timer ticks (Assignment 1 design decision #7) | Multipliers in the float functions in `bambu.log`; cycles spent in `Requote` |
  | `CalcMicroprice` divides 64-bit numbers | A divider is large and takes many cycles | `bambu.log`; cycles |
  | 64-bit integers throughout (prices, cash, position) | A 64-bit multiply is built from several 18×18 blocks | `bambu.log` |
  | `market_maker_top` copies the message in (64 bytes) and all 4 orders out (4 × 64 bytes), one access at a time, on every event | About 320 memory accesses per event, even when no order is sent | Cycles on events that send no order |
  | The price ladder scans for the next level when the best level empties | The loop length depends on the gap | Worst-case cycles |

- **Noise floor:** not measurable yet (no clock frequency until it fits). Done in Phase 3.

### Phase 3: Make it fit (2–4 h) → `notes/04-fit.md`

For each change: `make verify`, `make hls`, `make verify-rtl`, `make timing`, a row in the results table, a commit and a tag.

- **Likely first change: move the cold path to `software/`**, which both the assignment and design.pdf §3.1 offer. Assignment 1's `OnTimer` (sample the mid, update the volatility, compute the credit, check the loss limit) moves into `software/cold_path.cpp`; the hardware uses the `credit` and `halt` that arrive with the timer event. Details to work out so the orders stay identical:
  - the credit before the first timer tick;
  - exactly when the halt cancels orders;
  - which chip state the software needs, and when it reads it.
- Then whatever Phase 2 shows is left.

**Done when:** `make timing` places and routes. Then measure the noise floor with a few placement seeds: Assignment 2 used 10, but each run here is ~10 minutes, so 3–5.

### Phase 4: Cut latency (3–5 h) → `notes/05-latency.md`

- **The metric:** cycles (from `make verify-rtl`, mean and worst, market data and execution reports) × minimum period (from `make timing`). Compare in ns, never cycles or MHz alone (design.pdf §4.3).
- **Directions to try (hypotheses):**
  - take work off the hot path, e.g. copy only the bytes and orders actually used;
  - narrower types, fewer and cheaper operations;
  - Bambu options: a sweep of `HLS_CLOCK_PERIOD` (fewer cycles at a slower clock vs more cycles at a faster one), optimisation level, loop options; latency in ns for each;
  - the first event's cycles (reported separately).
- Same checks, row and tag for each change.

### Phase 4b: Experiments (optional) → `exp-*` branches, never merged

| Experiment | Question it answers |
|---|---|
| Keep the cold path in hardware, rewritten in fixed-point integers | Why move it to software instead? |
| `HLS_CLOCK_PERIOD` sweep | Why this clock period? |
| The alternative to each kept change | Why this and not that? |

### Phase 5: Write-up (2–3 h) → `notes/06-writeup-reference.md`, `docs/write-up.tex`

Same as Assignment 2:
1. I write a facts sheet, a reference one-page version and a long version, with every number sourced.
2. You write your own draft in `write-up.tex`.
3. I review the facts and wording, and check it fits on one page.
4. The appendix: the results table after each change, and the cold path in software.
5. The AI-use statement page.
6. Compile on Overleaf (no LaTeX on this Mac), then commit the `.tex` and the PDF.

### Phase 6: Interview prep (3–4 h) → `notes/07-interview-prep.md`

Same structure as Assignment 2's [notes/09](../../assignment02/notes/09-interview-prep.md):
- numbers to know by heart;
- the whole assignment in 60 seconds;
- every file we changed, and every file we didn't;
- each change: what, why, strengths, weaknesses, alternatives;
- how we found things out;
- the write-up, sentence by sentence;
- a question bank, honest answers to awkward questions, a glossary;
- mock interviews: two or three rounds, the last one timed.

---

## 6. Sessions and time

**The submission deadline is 2026-11-30**, two days from the start. The interview is probably 2026-12-03 or 12-04. So the work before the deadline is compressed, and interview prep comes after submitting:

| When | Phases | Notes |
|---|---|---|
| 28 Nov | 0 Setup, 1 Understand (short), 2 Diagnose | Tool downloads and the starter's `make timing` run in the background while we read the code |
| 29 Nov | 3 Fit, 4 Latency | The core. One change at a time, each measured |
| 30 Nov | Last measurements, 5 Write-up, submit | No new changes after the write-up starts |
| 1–3 Dec | 4b Experiments (only if useful for the interview), 6 Interview prep and mocks | Done after submitting, so they can't break the submission |

Each measured step costs at least ~15 minutes of waiting (`hls` + `verify-rtl` + `timing`), and more under emulation. These are estimates, not measurements.

---

## 7. Open items

- ~~The deadline and the interview date~~: submission 2026-11-30; interview probably 3–4 Dec.
- ~~Toolchain~~: Docker on this Mac (option A).
- ~~GitHub repo~~: public `ParvaPatel/TechInFinanceAssignment03`, as in Assignment 2.
- Submission form and PDF name (Assignment 2: `psp8502_writeup.pdf` and `assignment02-psp8502.zip`). Check the course page.
