#!/usr/bin/env bash
# bench/real_programs.sh
# Runs agu-opt over C files and totals offset assignment cost per function.
# Functions with fewer than 3 variables in memory are left out: with R = 1
# every layout of them costs 0. "Solved" means at most 11 variables, so the
# brute-force optimum is known. Copies are counted over every function; with
# G > 0 "merged" is how many conservative coalescing removed.
#
#   bench/real_programs.sh build/agu-opt file.c ...
#   AGU_CFLAGS="-I dir" bench/real_programs.sh build/agu-opt file.c ...
#   AGU_OPTS="-G 4" bench/real_programs.sh build/agu-opt file.c ...
set -uo pipefail
tool=$1; shift

for f in "$@"; do
    "$tool" ${AGU_OPTS:-} --summary "$f" | tail -n +2 || echo "skipped $f" >&2
done | awk '
{ cp += $7; if ($8 != "-") { allocated = 1; mg += $8 } }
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
    if (allocated && cp > 0) printf "copies between webs: %d, coalesced %d (%.1f%%)\n", cp, mg, 100 * mg / cp
    else printf "copies between webs: %d\n", cp
}'
