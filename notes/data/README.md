# Raw measurements

The source of every number in [../04-changes.md](../04-changes.md) and [../03-baseline.md](../03-baseline.md). Copied on 2026-11-28 from the scratch workspace where each step was first built and measured.

## Where each number was measured

| Folder | Code | Measured on |
|---|---|---|
| `starter` | tag `starter` | this repo |
| `step1` … `step8` | the steps of [04-changes.md](../04-changes.md), each on top of the one before | a scratch copy built from this repo. **Every step was then reproduced on this repo** (tags `step-1-cold-path` … `step-8-write-words`): every cycle count and every `make timing` result is identical. Step 3's `make timing` was stopped on both (it doesn't finish routing) |
| `step8-period-5ns` … `step8-period-30ns` | step 8, built with `HLS_CLOCK_PERIOD=5`, 15, 20, 22, 25, 30 | scratch copy. **20 ns is the final design** (tag `step-9-clock-20ns`), reproduced on this repo with identical results |
| `step8-no-chain-memories`, `step8-period-20ns-no-chain-memories` | step 8 at 10 ns and 20 ns, `BAMBU_FLAGS=--do-not-chain-memories` | scratch copy |
| `step8-unroll-division` | step 8 plus `#pragma unroll` on the division loop | scratch copy |
| `exp-unroll-order-copy` | `step-9-clock-20ns` plus the order-copy loop fully unrolled (scratch branch of the same name) | scratch copy; 4 placements in `seeds.txt` (`unroll-seed*`) |
| `exp-pipeline-A-separate-functions`, `-B-pipeline-division`, `-C-pipeline-ladder-scan` | `step-9-clock-20ns` with `DivideBelow2To21` and `RecomputeBest` as separate functions (A), plus `--pipelining` on the division (B) or the ladder scan (C, Bambu error) | scratch branch `exp-loop-pipeline` |
| `exp-retiming-dff`, `exp-retiming-noop` | `step-9-clock-20ns`'s Verilog, synthesized with `synth_ecp5 -dff` (real) or `-retime` (silently ignored by Yosys 0.70: not a result) | scratch branch `exp-retiming` |
| `step8-always-inline` | step 8 plus `__attribute__((always_inline))` on `Requote` and `Book::Reduce` | scratch copy |

The scratch steps 1–8 differ from the code committed here only in comments and in when the unused floating-point code is deleted (step 1 here). That changes no hardware: the generated Verilog has the same size, the same multipliers and identical cycle counts.

## The files

| File | What it is | From |
|---|---|---|
| `latency.txt` | Cycles per event kind, for each of the 7 scenarios | `build/verify-rtl/<scenario>/latency.txt` after `make verify-rtl` |
| `timing-report.txt` | The summary `make timing` prints: clock, resources, or "does not fit" | the end of `make timing`'s output |
| `pnr-excerpt.txt` | nextpnr's resource table and its critical-path report | `build/timing/pnr.log` |
| `step3/pnr-excerpt-stopped.txt` | The router's progress when step 3's run was stopped | `build/timing/pnr.log` |
| `seeds.txt` | Max clock of the same netlist placed with different seeds (placement noise) | `nextpnr-ecp5 … --seed N`, same arguments as `make timing` |
| `cycles.py` | Summarises the `latency.txt` files of several steps into one table | `python3 notes/data/cycles.py <dir with step folders> step1 step2 …` (expects `<step>/verify-rtl/*/latency.txt`) |
| `mults.py`, `mems.py` | List the multiplier units and the memories in a generated `market_maker_top.v` | `python3 notes/data/mults.py build/hls/market_maker_top.v` |

**Not a result:** `step3/timing-report.txt` explains why its run has no clock frequency.

Latency in ns, wherever it appears in the notes, is calculated: cycles from `latency.txt` × the minimum clock period from `timing-report.txt`.
