#!/bin/sh
# This file was generated with the help of Claude Code.
#
# Summarizes nextpnr-ecp5's log for `make timing`: the maximum clock
# frequency, the minimum clock period (and how much of it is logic vs
# routing), and how much of the chip the design uses. If the design didn't
# fit, says so, and shows what it would need. Exits 1 then.
#
#   timing/report.sh build/timing/pnr.log
set -eu

log=$1

utilization() {
    grep -E "^Info:[[:space:]]+$1:" "$log" | tail -1 | sed -E 's/.*: *([0-9]+)\/ *([0-9]+) +([0-9]+%).*/\1 of \2 (\3)/'
}

usage() {
    printf '  logic cells (LUTs)   %s\n' "$(utilization TRELLIS_COMB)"
    printf '  flip-flops           %s\n' "$(utilization TRELLIS_FF)"
    printf '  block RAMs           %s\n' "$(utilization DP16KD)"
    printf '  multipliers          %s\n' "$(utilization MULT18X18D)"
}

echo "Timing: ECP5 LFE5U-85F, speed grade 6"
echo

if ! grep -q "Max frequency for clock" "$log"; then
    echo "  The design does not fit the chip; place and route failed:"
    grep -m1 '^ERROR' "$log" | sed 's/^/    /'
    echo
    echo "  What it needs (over 100% doesn't fit):"
    usage
    exit 1
fi

fmax=$(grep "Max frequency for clock" "$log" | tail -1 | sed -E 's/.*: ([0-9.]+) MHz.*/\1/')
split=$(grep -E "ns logic, [0-9.]+ ns routing" "$log" | tail -1 | sed -E 's/^Info: *//')

printf '  max clock frequency  %s MHz\n' "$fmax"
printf '  min clock period     %s ns  (%s)\n' "$(awk -v f="$fmax" 'BEGIN { printf "%.2f", 1000 / f }')" "$split"
usage
