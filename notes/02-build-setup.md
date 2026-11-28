# Build setup on this Mac, and the starting point

*Written 2026-11-28. Previous: [00-plan.md](00-plan.md).*

## Contents

1. [Summary](#1-summary)
2. [The problem: Bambu runs only on x86-64 Linux](#2-the-problem-bambu-runs-only-on-x86-64-linux)
3. [The fix: an x86-64 Debian 12 container](#3-the-fix-an-x86-64-debian-12-container)
4. [How to build (every session)](#4-how-to-build-every-session)
5. [Rebuilding the environment from scratch](#5-rebuilding-the-environment-from-scratch)
6. [The starting point](#6-the-starting-point)

---

## 1. Summary

| | Result |
|---|---|
| Problem | Bambu (the HLS tool) is only built for x86-64 Linux. This Mac is arm64 (Apple Silicon) |
| Fix | Every `make` target runs inside a Docker container: Debian 12, x86-64, emulated by Rosetta. No project file changes |
| Container | `a3`, from image `a3-env` (Debian 12.15, GCC 12.2.0, GNU Make 4.3). The project folder is shared into it at the same path as on the Mac |
| `tools/` | A Docker volume `a3-tools`, mounted over `tools/`: 5.8 GB that never touches the Mac's folder, git, or the submission |
| Second problem | `make tools` could not unpack Bambu under Rosetta (`Exec format error`). **Fix:** zero 3 marker bytes in the downloaded AppImage, then run the Makefile's own install steps by hand (section 3b) |
| Starter | `make verify` and `make verify-rtl` 7 of 7 PASS; `make timing` fails: needs **313 of 156 multipliers** (section 6) |

---

## 2. The problem: Bambu runs only on x86-64 Linux

- design.pdf §4.1: "an x86-64 Linux machine: Bambu runs nowhere else … on a Mac, use an x86-64 Linux machine or virtual machine".
- The Makefile enforces it: on any other system `make tools` stops with `error: Bambu only runs on x86-64 Linux`.
- This Mac: `uname -m` prints `arm64`.

The other tools (Verilator, Yosys, nextpnr) do have Mac builds, but `make verify-rtl` and `make timing` need Bambu's output, so the whole flow has to run where Bambu runs.

---

## 3. The fix: an x86-64 Debian 12 container

**What runs where:**

```
 Mac (arm64)                          Docker Desktop's Linux VM
 ───────────                          ─────────────────────────
 VS Code, git, notes                  container "a3"  (linux/amd64, Debian 12)
 /Users/Shared/d/.../assignment03 ◄──► same path inside the container (shared folder)
                                      tools/ = Docker volume "a3-tools" (not on the Mac)
                                      x86-64 instructions → Rosetta → Apple CPU
```

**Why each choice:**

| Choice | Why |
|---|---|
| Docker Desktop | Already installed and running on this Mac |
| `linux/amd64` | Bambu needs x86-64. Docker runs it under emulation |
| Rosetta, not QEMU | Rosetta translates x86-64 code ahead of time and is much faster than QEMU. Checked: inside the container `/proc/cpuinfo` shows `VirtualApple @ 2.50GHz`, which is Rosetta |
| Debian 12 | design.pdf §4.1: "the codebase was tested with GCC 12 on Debian 12". The container has GCC 12.2.0, so we build the same way the graders do |
| Same path inside and outside | Paths in logs and error messages work on the Mac too, and the Makefile's absolute paths have no spaces |
| `tools/` in a Docker volume | 6 GB of tools stay off the Mac's folder (which Docker shares more slowly) and can't end up in git or in the submission zip. `tools/` is in `.gitignore` anyway |
| Every target in the container, `make verify` included | One environment means `build/` never mixes Mac and Linux object files |

### 3b. Unpacking Bambu under Rosetta

**The symptom.** `make tools` downloaded both archives and checked their SHA-256, then:

```
./bambu.AppImage.part: cannot execute binary file: Exec format error
make: *** [Makefile:130: …/tools/bambu/.installed-2024.10] Error 126
```

**The cause.** Bambu comes as an AppImage: a small x86-64 program with the tools packed inside it. The Makefile runs it once with `--appimage-extract` to unpack them.

- Linux decides how to run a program by its first bytes. Rosetta is registered for "x86-64 program" by an exact pattern of the first 20 bytes.
- An AppImage writes its own marker, `AI\x02`, into bytes 8–10, which are normally zero. Checked with `od`:

  ```
  0000000 7f 45 4c 46 02 01 01 00 41 49 02 00 ...
                                  A  I  02
  ```
- So the pattern doesn't match, Rosetta is never asked, and the arm64 kernel can't run x86-64 code itself: `Exec format error`.

**The fix.** Zero those three bytes in the downloaded file (they're only a marker), then do exactly the Makefile's remaining install steps by hand. The Makefile is unchanged.

```sh
docker exec a3 bash -c 'set -e; cd tools; printf "\0\0\0" | dd of=bambu.AppImage.part bs=1 seek=8 count=3 conv=notrunc status=none; chmod +x bambu.AppImage.part; rm -rf bambu squashfs-root; ./bambu.AppImage.part --appimage-extract > /dev/null; mv squashfs-root bambu; rm -rf bambu/clang+llvm-12* bambu.AppImage.part; mkdir -p bambu-include/gnu; touch bambu-include/gnu/stubs-32.h; touch bambu/.installed-2024.10'
```

The SHA-256 check had already passed on the untouched download, so the file is the pinned version. Unpacking took 13 s. The programs inside are ordinary x86-64 programs, which Rosetta runs.

**Result:** `make tools` prints Verilator 5.053, Yosys 0.70+16, nextpnr-0.11.1-63, Bambu 2024.10.

---

## 4. How to build (every session)

The container keeps running in the background. If Docker Desktop was restarted, start it again first:

```sh
docker start a3
```

Then any target, from the Mac terminal (no need to enter the container):

```sh
cd /Users/Shared/d/NYU/SEM3/Finance/assignment03
docker exec a3 make verify
docker exec a3 make hls
docker exec a3 make verify-rtl
docker exec a3 make timing
```

To open a shell inside it instead:

```sh
docker exec -it a3 bash
```

---

## 5. Rebuilding the environment from scratch

Only needed if the container or image is deleted. The image:

```sh
docker build -t a3-env --platform linux/amd64 - <<'EOF'
FROM debian:12
RUN apt-get update && apt-get install -y --no-install-recommends make curl ca-certificates g++ perl python3 procps file && rm -rf /var/lib/apt/lists/*
EOF
```

The container:

```sh
P=/Users/Shared/d/NYU/SEM3/Finance/assignment03
docker run -d --name a3 --platform linux/amd64 -v "$P":"$P" -v a3-tools:"$P"/tools -w "$P" a3-env sleep infinity
docker exec a3 make tools
```

If the `a3-tools` volume still exists, `make tools` finds the tools already installed and does nothing.

---

## 6. The starting point

The starter, tag `starter`, measured on 2026-11-28 in the container.

| Target | Result | Time |
|---|---|---|
| `make` | Builds, no warnings | 2.6 s |
| `make verify` | 7 of 7 PASS (basic, empty_side, gap, loss, position, quiet, sweep) | 0.5 s |
| `make hls` | Writes `build/hls/market_maker_top.v` (66,841 lines) | 33 s |
| `make verify-rtl` | 7 of 7 PASS; cycles below | 28 s |
| `make timing` | **Does not fit**: place and route fails on the first multiplier it can't place | 3 min 53 s |

**Cycles** (`make verify-rtl`, `build/verify-rtl/<scenario>/latency.txt`):

| Scenario | Market data: events, mean, max | Execution reports: events, mean, max | Timer: events, mean, max |
|---|---|---|---|
| basic | 27, 1,065, 1,239 | 16, 1,055, 1,133 | 10, 1,028, 1,096 |
| empty_side | 15, 1,033, 1,222 | 6, 993, 1,027 | 20, 968, 1,096 |
| gap | 11, 1,011, 1,204 | 4, 975, 1,027 | 20, 1,000, 1,095 |
| loss | 51, 1,027, 1,229 | 26, 1,042, 1,150 | 40, 1,005, 1,182 |
| position | 50, 1,079, 1,247 | 36, 1,039, 1,121 | 30, 1,032, 1,096 |
| quiet | 25, 1,023, 1,204 | 2, 1,025, 1,027 | 20, 990, 994 |
| sweep | 25, 1,063, 1,245 | 13, 1,029, 1,098 | 20, 1,011, 1,096 |

First event (includes start-up): **36,848 cycles** in every scenario.

**Resources** (`make timing`, `build/timing/pnr.log`):

| | Needed | ECP5 LFE5U-85F has | |
|---|---|---|---|
| Multipliers (MULT18X18D) | **313** | 156 | **200%** |
| Logic cells (LUTs) | 72,057 | 83,640 | 86% |
| Flip-flops | 31,870 | 83,640 | 38% |
| Block RAM (DP16KD) | 122 | 208 | 58% |

These match design.pdf §4.4 (313 multipliers, 85% logic, 58% block RAM; ~1,000–1,100 cycles per market data message, up to ~1,250; first event ~37,000). Logic is 86% here against the document's 85%, the kind of small difference design.pdf §4.3 says to expect between runs.

**One thing the numbers already show:** timer ticks take ~970–1,030 cycles, almost as many as market data, although a timer never runs `Requote`. So most of an event's cycles are something every event does. [03-baseline.md](03-baseline.md) finds what.
