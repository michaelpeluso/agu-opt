#!/usr/bin/env bash
# bench/real_programs.sh
# Runs agu-opt over C files and totals offset assignment cost per function.
# Functions with fewer than 3 variables in memory are left out: with R = 1
# every layout of them costs 0. "Solved" means at most 11 variables, so the
# brute-force optimum is known.
#
#   bench/real_programs.sh build/agu-opt file.c ...
#   AGU_CFLAGS="-I dir" bench/real_programs.sh build/agu-opt file.c ...
set -uo pipefail
tool=$1; shift

for f in "$@"; do
    "$tool" --summary "$f" | tail -n +2 || echo "skipped $f" >&2
done | awk '
$3 >= 3 {
    n++; fu += $4; gr += $5
    if ($5 > $4) worse++
    if ($6 != "-") { m++; sfu += $4; sgr += $5; op += $6; if ($5 == $6) hit++ }
}
END {
    printf "functions with 3+ variables in memory: %d\n", n
    printf "  greedy vs first use, all:  %d vs %d  (%.1f%% lower), greedy worse in %d\n", gr, fu, 100 * (fu - gr) / fu, worse
    printf "solved exactly (<= 11 variables): %d\n", m
    printf "  first use %d, greedy %d, optimal %d\n", sfu, sgr, op
    printf "  greedy above optimal %.1f%%, greedy exactly optimal %d/%d\n", 100 * (sgr - op) / op, hit, m
}'
