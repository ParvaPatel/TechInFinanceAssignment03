# This file was generated with the help of Claude Code.
#
# Assignment 3: the market maker in C++, compiled to hardware with high-level
# synthesis (HLS).
#
#   make             build build/testbench (your design as ordinary C++)
#   make verify      run your design, as C++, on every fixture; check its
#                    orders match assignment 1's (fast; no FPGA tools needed)
#   make hls         compile your design to Verilog with Bambu (build/hls/)
#   make verify-rtl  run the generated Verilog under Verilator on every
#                    fixture; check its orders, and print the cycles each
#                    kind of event takes
#   make timing      synthesize, place and route the generated Verilog for
#                    the ECP5; print its maximum clock frequency and
#                    resource use (several minutes)
#   make tools       download and unpack the pinned toolchain into tools/
#                    (OSS CAD Suite, and Bambu; about 2 GB to download)
#   make clean       remove build/
#   make clean-tools remove tools/
#
# Your code is everything in design/ (the hardware, compiled by Bambu) and
# software/ (the software cold path, run on the CPU on each timer tick). The
# hardware function's interface is design/top.h; don't change it (the
# testbench depends on it).

SHELL := /bin/bash

# ---------------------------------------------------------------------------
# Toolchain, pinned so everyone gets the same versions (results vary between
# versions).
#   - OSS CAD Suite (Verilator, Yosys, nextpnr), as in assignment 2.
#   - Bambu (PandA, Politecnico di Milano), the HLS compiler. It is only
#     built for x86-64 Linux; on Windows, use WSL2.
# ---------------------------------------------------------------------------

OSS_CAD_RELEASE := 2026-10-14
BAMBU_VERSION   := 2024.10
BAMBU_SHA256    := e4f0214496a5d35de1932975b0f41cd95bc33a53a904fc565d6c2cb01df40773

TOOLS_DIR   := tools
OSS_CAD_DIR := $(TOOLS_DIR)/oss-cad-suite
TOOLS_BIN   := $(abspath $(OSS_CAD_DIR)/bin)
BAMBU_DIR   := $(abspath $(TOOLS_DIR)/bambu)

UNAME_S := $(shell uname -s)
UNAME_M := $(shell uname -m)

ifeq ($(UNAME_S),Linux)
  ifeq ($(UNAME_M),x86_64)
    OSS_CAD_PLATFORM := linux-x64
    OSS_CAD_SHA256   := a6ccc6b96b2d985336a1061c78b2fd2bdd73e0f68690da17db88e00457881a11
    BAMBU_SUPPORTED  := yes
  else ifeq ($(UNAME_M),aarch64)
    OSS_CAD_PLATFORM := linux-arm64
    OSS_CAD_SHA256   := ac908e60bbac62673565250c5ca5cd774c5066c440a418bc108d78da1762f86c
  endif
else ifeq ($(UNAME_S),Darwin)
  ifeq ($(UNAME_M),arm64)
    OSS_CAD_PLATFORM := darwin-arm64
    OSS_CAD_SHA256   := 2dbecc2a8622076e12341132fec9fefd32dad0f10b2fd019172c7c9ad270cda4
  else ifeq ($(UNAME_M),x86_64)
    OSS_CAD_PLATFORM := darwin-x64
    OSS_CAD_SHA256   := 358daf849d1f38d7d343c45a73d72bfb7d280a62615bdbbb7a96c1f061594dc5
  endif
endif

OSS_CAD_ARCHIVE := oss-cad-suite-$(OSS_CAD_PLATFORM)-$(subst -,,$(OSS_CAD_RELEASE)).tgz
OSS_CAD_URL     := https://github.com/YosysHQ/oss-cad-suite-build/releases/download/$(OSS_CAD_RELEASE)/$(OSS_CAD_ARCHIVE)
OSS_CAD_STAMP   := $(OSS_CAD_DIR)/.installed-$(OSS_CAD_RELEASE)
BAMBU_URL       := https://release.bambuhls.eu/bambu-$(BAMBU_VERSION).AppImage
BAMBU_STAMP     := $(BAMBU_DIR)/.installed-$(BAMBU_VERSION)

# Every recipe uses the pinned tools first, without changing your shell.
export PATH := $(TOOLS_BIN):$(PATH)

# Checks a download's SHA-256: $(call check_sha256,file,expected).
check_sha256 = \
	if command -v sha256sum >/dev/null; then actual=$$(sha256sum $(1) | cut -d' ' -f1); \
	else actual=$$(shasum -a 256 $(1) | cut -d' ' -f1); fi; \
	if [ "$$actual" != "$(2)" ]; then \
		echo "error: checksum mismatch for $(1)" >&2; \
		echo "       expected $(2)" >&2; \
		echo "       got      $$actual" >&2; \
		rm -f $(1); exit 1; \
	fi

.PHONY: all tools clean-tools verify hls verify-rtl timing clean

all: build/testbench

tools: $(OSS_CAD_STAMP) $(BAMBU_STAMP)
	@echo "Toolchain ready:"
	@echo "  $$(verilator --version)"
	@echo "  $$(yosys -V)"
	@echo "  $$(nextpnr-ecp5 --version 2>&1 | head -1)"
	@echo "  Bambu $(BAMBU_VERSION)"

$(OSS_CAD_STAMP):
	@if [ -z "$(OSS_CAD_PLATFORM)" ]; then \
		echo "error: no OSS CAD Suite build for $(UNAME_S)/$(UNAME_M)." >&2; \
		echo "       On Windows, use WSL2 and run make there." >&2; \
		exit 1; \
	fi
	@mkdir -p $(TOOLS_DIR)
	@echo "Downloading $(OSS_CAD_ARCHIVE) (~500-750 MB)..."
	curl -fL --retry 3 --progress-bar -o $(TOOLS_DIR)/$(OSS_CAD_ARCHIVE).part $(OSS_CAD_URL)
	@echo "Checking SHA-256..."
	@$(call check_sha256,$(TOOLS_DIR)/$(OSS_CAD_ARCHIVE).part,$(OSS_CAD_SHA256))
	@echo "Unpacking into $(OSS_CAD_DIR)..."
	@rm -rf $(OSS_CAD_DIR)
	tar -xzf $(TOOLS_DIR)/$(OSS_CAD_ARCHIVE).part -C $(TOOLS_DIR)
	@rm -f $(TOOLS_DIR)/$(OSS_CAD_ARCHIVE).part
	@touch $@

# Bambu comes as an AppImage. It is unpacked once (so it runs without FUSE);
# the copy of clang 12 it also carries is removed (we use clang 16), leaving
# about 3.3 GB. tools/bambu-include stands in for the one 32-bit C library
# header Bambu needs (gnu/stubs-32.h), so you don't need 32-bit system
# packages: Bambu compiles your C++ for a 32-bit target.
$(BAMBU_STAMP):
	@if [ "$(BAMBU_SUPPORTED)" != yes ]; then \
		echo "error: Bambu only runs on x86-64 Linux (this is $(UNAME_S)/$(UNAME_M))." >&2; \
		echo "       On Windows, use WSL2. Otherwise use an x86-64 Linux machine or VM." >&2; \
		exit 1; \
	fi
	@mkdir -p $(TOOLS_DIR)
	@echo "Downloading Bambu $(BAMBU_VERSION) (~1.4 GB)..."
	curl -fL --retry 3 --progress-bar -o $(TOOLS_DIR)/bambu.AppImage.part $(BAMBU_URL)
	@echo "Checking SHA-256..."
	@$(call check_sha256,$(TOOLS_DIR)/bambu.AppImage.part,$(BAMBU_SHA256))
	@echo "Unpacking into $(BAMBU_DIR) (a minute or two)..."
	@chmod +x $(TOOLS_DIR)/bambu.AppImage.part
	@rm -rf $(BAMBU_DIR) $(TOOLS_DIR)/squashfs-root
	@cd $(TOOLS_DIR) && ./bambu.AppImage.part --appimage-extract > /dev/null
	@mv $(TOOLS_DIR)/squashfs-root $(BAMBU_DIR)
	@rm -rf $(BAMBU_DIR)/clang+llvm-12* $(TOOLS_DIR)/bambu.AppImage.part
	@mkdir -p $(TOOLS_DIR)/bambu-include/gnu
	@touch $(TOOLS_DIR)/bambu-include/gnu/stubs-32.h
	@touch $@

clean-tools:
	rm -rf $(TOOLS_DIR)

# Stop with a clear message if `make tools` hasn't been run, rather than
# falling back to whatever tools happen to be installed on the system.
REQUIRE_OSS_CAD = @test -f $(OSS_CAD_STAMP) || { echo "error: toolchain not installed; run 'make tools' first" >&2; exit 1; }
REQUIRE_BAMBU   = @test -f $(BAMBU_STAMP) || { echo "error: Bambu not installed; run 'make tools' first" >&2; exit 1; }

# ---------------------------------------------------------------------------
# The testbench: assignment 1's simulator (sim/, C++20) driving your design,
# with your software cold path (software/, C++20, the CPU's code) calling it
# on timer ticks. Your design compiles as C++14 (what Bambu accepts), with
# its namespaces renamed so its copies of the message types don't clash with
# the simulator's; the two only share design/top.h.
# ---------------------------------------------------------------------------

BUILD := build
CXX   ?= g++

SIM_FLAGS    := -std=c++20 -O2 -Wall -Wextra -I.
DESIGN_FLAGS := -std=c++14 -O2 -Wall -Wextra -Wno-unknown-pragmas -Idesign -Dsim=hls_sim -Dapp=hls_app

SIM_SOURCES    := sim/messages/format.cpp sim/exchange/order_book.cpp sim/exchange/exchange.cpp \
	sim/replay/scenario.cpp sim/runtime/capture.cpp sim/runtime/simulator.cpp
DESIGN_SOURCES := $(shell find design -name '*.cpp' | sort)
DESIGN_HEADERS := $(shell find design -name '*.h' | sort)
SIM_HEADERS    := $(shell find sim -name '*.h' | sort)
SOFTWARE_SOURCES := $(shell find software -name '*.cpp' | sort)
SOFTWARE_HEADERS := $(shell find software -name '*.h' | sort)

SIM_OBJECTS      := $(SIM_SOURCES:%.cpp=$(BUILD)/%.o)
DESIGN_OBJECTS   := $(DESIGN_SOURCES:%.cpp=$(BUILD)/%.o)
SOFTWARE_OBJECTS := $(SOFTWARE_SOURCES:%.cpp=$(BUILD)/%.o)

$(BUILD)/sim/%.o: sim/%.cpp $(SIM_HEADERS)
	@mkdir -p $(@D)
	$(CXX) $(SIM_FLAGS) -c $< -o $@

$(BUILD)/software/%.o: software/%.cpp $(SOFTWARE_HEADERS) $(SIM_HEADERS)
	@mkdir -p $(@D)
	$(CXX) $(SIM_FLAGS) -c $< -o $@

$(BUILD)/design/%.o: design/%.cpp $(DESIGN_HEADERS)
	@mkdir -p $(@D)
	$(CXX) $(DESIGN_FLAGS) -c $< -o $@

$(BUILD)/testbench.o: testbench/main.cpp design/top.h $(SIM_HEADERS) $(SOFTWARE_HEADERS)
	@mkdir -p $(@D)
	$(CXX) $(SIM_FLAGS) -Idesign -c $< -o $@

$(BUILD)/testbench: $(BUILD)/testbench.o $(DESIGN_OBJECTS) $(SIM_OBJECTS) $(SOFTWARE_OBJECTS)
	$(CXX) -o $@ $^

# Scenarios with assignment 1's expected order stream (<name>.expected).
FIXTURES := $(patsubst %.expected,%,$(wildcard sim/fixtures/*.expected))

verify: $(BUILD)/testbench
	@status=0; \
	for f in $(FIXTURES); do \
		name=$$(basename $$f); out=$(BUILD)/verify/$$name; \
		./$(BUILD)/testbench $$f.scn $$out || { echo "FAIL $$name (error)"; status=1; continue; }; \
		if diff -u $$f.expected $$out/orders.txt > $$out/diff.txt; then \
			echo "PASS $$name"; \
		else \
			echo "FAIL $$name (see $$out/diff.txt)"; status=1; \
		fi; \
	done; \
	exit $$status

# ---------------------------------------------------------------------------
# HLS: Bambu compiles design/ into build/hls/market_maker_top.v. The RAMs it
# creates are initialized from .mem files next to it, which Verilator and
# Yosys read from that directory.
#
# HLS_CLOCK_PERIOD is the clock period (ns) Bambu schedules for, and
# BAMBU_FLAGS takes any other Bambu options you want to try (see
# `tools/bambu/AppRun --help`, or ask for them on the command line:
# make hls BAMBU_FLAGS="...").
#
# --device-name is an AMD part, so Bambu writes plain Verilog; `make timing`
# then synthesizes that Verilog for the ECP5. (Bambu's own ECP5 target
# writes Verilog that needs Lattice's tools.)
#
# --channels-type=MEM_ACC_11 gives each memory one port. By default Bambu
# makes them dual-port with byte enables, which Yosys can't map to the
# ECP5's block RAM: it builds them from logic instead, and runs out of time
# and memory doing it.
# ---------------------------------------------------------------------------

HLS_DIR          := $(BUILD)/hls
# 20 ns: the lowest measured latency (cycles x the ECP5's period); see notes/04-changes.md section 10.
HLS_CLOCK_PERIOD ?= 20
BAMBU_FLAGS      ?=
BAMBU_INCLUDES   := -I$(CURDIR)/design -I$(abspath $(TOOLS_DIR)/bambu-include) \
	$(if $(wildcard /usr/include/x86_64-linux-gnu),-I/usr/include/x86_64-linux-gnu)

BAMBU_OPTIONS := --top-fname=market_maker_top --std=c++14 --compiler=I386_CLANG16 -lm -O2 \
	--channels-type=MEM_ACC_11 --device-name=xc7a100t-1csg324-VVD \
	--clock-period=$(HLS_CLOCK_PERIOD) $(BAMBU_INCLUDES) $(BAMBU_FLAGS)

# Rewritten only when the options change, so that changing them (on the
# command line, say) reruns Bambu.
$(BUILD)/bambu.options: FORCE
	@mkdir -p $(BUILD)
	@echo '$(BAMBU_OPTIONS)' | cmp -s - $@ || echo '$(BAMBU_OPTIONS)' > $@

FORCE:

$(HLS_DIR)/market_maker_top.v: $(DESIGN_SOURCES) $(DESIGN_HEADERS) $(BUILD)/bambu.options
	$(REQUIRE_BAMBU)
	@rm -rf $(HLS_DIR) && mkdir -p $(HLS_DIR)
	@echo "Compiling design/ to Verilog with Bambu (about a minute)..."
	@cd $(HLS_DIR) && APPDIR=$(BAMBU_DIR) OWD=$$(pwd) ARGV0=bambu $(BAMBU_DIR)/AppRun \
		$(addprefix $(CURDIR)/,$(DESIGN_SOURCES)) $(BAMBU_OPTIONS) > bambu.log 2>&1 \
		|| { grep -iE 'error' bambu.log | head -20 >&2; \
		     echo "error: Bambu failed (log: $(HLS_DIR)/bambu.log)" >&2; exit 1; }
	@# Bambu's generic RAM module names a default init file even where every
	@# instance overrides it; Yosys still opens it.
	@cd $(HLS_DIR) && touch array.mem array_a.mem array_b.mem
	@echo "Wrote $@ (log: $(HLS_DIR)/bambu.log)"

hls: $(HLS_DIR)/market_maker_top.v

# ---------------------------------------------------------------------------
# RTL verification: the testbench, built against the generated Verilog
# (Verilated) instead of the C++. See testbench/rtl_board.h.
# ---------------------------------------------------------------------------

VERILATOR_FLAGS := --cc --exe --build -j 0 -O2 -Wno-fatal -Wno-lint -Wno-style \
	--top-module market_maker_top --prefix Vmarket_maker_top \
	-CFLAGS "-std=c++20 -O2 -DMARKET_MAKER_RTL -I$(CURDIR) -I$(CURDIR)/testbench -I$(CURDIR)/design"

$(BUILD)/testbench_rtl: $(HLS_DIR)/market_maker_top.v testbench/main.cpp testbench/rtl_board.h \
		design/top.h $(SIM_SOURCES) $(SIM_HEADERS) $(SOFTWARE_SOURCES) $(SOFTWARE_HEADERS)
	$(REQUIRE_OSS_CAD)
	@echo "Building $@ (Verilating the generated Verilog; about 30 s)..."
	@verilator $(VERILATOR_FLAGS) -Mdir $(BUILD)/testbench_rtl_verilated -o $(abspath $@) \
		$(HLS_DIR)/market_maker_top.v \
		$(addprefix $(CURDIR)/,testbench/main.cpp $(SIM_SOURCES) $(SOFTWARE_SOURCES)) \
		> $(BUILD)/testbench_rtl.log 2>&1 \
		|| { tail -20 $(BUILD)/testbench_rtl.log >&2; exit 1; }

verify-rtl: $(BUILD)/testbench_rtl
	@status=0; \
	for f in $(FIXTURES); do \
		name=$$(basename $$f); out=$(abspath $(BUILD))/verify-rtl/$$name; \
		( cd $(HLS_DIR) && $(abspath $(BUILD))/testbench_rtl $(CURDIR)/$$f.scn $$out ) \
			|| { echo "FAIL $$name (error)"; status=1; continue; }; \
		if diff -u $$f.expected $$out/orders.txt > $$out/diff.txt; then \
			echo "PASS $$name"; \
		else \
			echo "FAIL $$name (see $$out/diff.txt)"; status=1; \
		fi; \
		sed 's/^/       /' $$out/latency.txt; \
	done; \
	exit $$status

# ---------------------------------------------------------------------------
# Timing: synthesis (Yosys) and place and route (nextpnr) of the generated
# Verilog for the ECP5 LFE5U-85F, speed grade 6, CABGA381 package (as in
# assignment 2). Placed out of context (no I/O pins). The placer aims for
# TIMING_GOAL_MHZ; the report shows what it achieved, met or not.
# ---------------------------------------------------------------------------

TIMING_DIR      := $(BUILD)/timing
TIMING_GOAL_MHZ ?= 100

$(TIMING_DIR)/synthesized.json: $(HLS_DIR)/market_maker_top.v
	$(REQUIRE_OSS_CAD)
	@mkdir -p $(TIMING_DIR)
	@echo "Synthesizing for the ECP5 (Yosys; a few minutes)..."
	@cd $(HLS_DIR) && yosys -q -l $(abspath $(TIMING_DIR))/synthesis.log \
		-p "read_verilog market_maker_top.v; synth_ecp5 -top market_maker_top -json $(abspath $@)" \
		> /dev/null \
		|| { echo "error: synthesis failed (log: $(TIMING_DIR)/synthesis.log)" >&2; exit 1; }

# If the design doesn't fit, nextpnr fails, but its log still says what the
# design needs; the report shows it.
$(TIMING_DIR)/pnr.log: $(TIMING_DIR)/synthesized.json
	@echo "Placing and routing (nextpnr; a few minutes)..."
	@nextpnr-ecp5 --85k --package CABGA381 --speed 6 --out-of-context \
		--freq $(TIMING_GOAL_MHZ) --timing-allow-fail --json $< > $@ 2>&1 || true

timing: $(TIMING_DIR)/pnr.log
	@sh timing/report.sh $<

clean:
	rm -rf $(BUILD)
