#!/usr/bin/env bash
# scripts/run_ablation.sh  —  full ablation study across all Embench benchmarks.
#
# Usage:
#   ./scripts/run_ablation.sh                        # x86_64, valgrind
#   ./scripts/run_ablation.sh --target armv7 --pi-host pi@192.168.1.109
#   ./scripts/run_ablation.sh --target x86_64 --bench "crc32 wikisort"
#
# Each benchmark's ablation table is written to:
#   results/<target>/<bench>/ablation/ablation.txt
# A master report is appended from all those files into:
#   results/<target>/ablation_master.txt

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

# ── defaults ──────────────────────────────────────────────────────────────────
TARGET="x86_64"
PI_HOST=""
BENCH_LIST=""          # empty = all benchmarks
EXTRA_ARGS=()

# ── parse args ────────────────────────────────────────────────────────────────
while [[ $# -gt 0 ]]; do
    case "$1" in
        --target)    TARGET="$2";    shift 2 ;;
        --pi-host)   PI_HOST="$2";   shift 2 ;;
        --bench)     BENCH_LIST="$2"; shift 2 ;;
        *)           EXTRA_ARGS+=("$1"); shift ;;
    esac
done

[[ -n "$PI_HOST" ]] && EXTRA_ARGS+=(--pi-host "$PI_HOST")

# ── benchmark list ────────────────────────────────────────────────────────────
ALL_BENCHMARKS=(
    crc32 huffbench matmult-int aha-mont64
    ud edn sglib-combined statemate wikisort
)
if [[ -n "$BENCH_LIST" ]]; then
    read -ra BENCHMARKS <<< "$BENCH_LIST"
else
    BENCHMARKS=("${ALL_BENCHMARKS[@]}")
fi

# ── output paths ─────────────────────────────────────────────────────────────
RESULTS_DIR="$ROOT/results/$TARGET"
MASTER="$RESULTS_DIR/ablation_master.txt"
mkdir -p "$RESULTS_DIR"

TIMESTAMP=$(date '+%Y-%m-%d %H:%M:%S')
TOTAL=${#BENCHMARKS[@]}

# ── header ───────────────────────────────────────────────────────────────────
{
    printf '=%.0s' {1..70}; echo
    echo "  MASTER ABLATION REPORT"
    echo "  Generated : $TIMESTAMP"
    echo "  Target    : $TARGET"
    echo "  Benchmarks: ${BENCHMARKS[*]}"
    printf '=%.0s' {1..70}; echo
    echo
} | tee "$MASTER"

# ── per-benchmark ablation ────────────────────────────────────────────────────
PASSED=0; FAILED=0
FAILED_NAMES=()

for bench in "${BENCHMARKS[@]}"; do
    echo "[$((PASSED + FAILED + 1))/$TOTAL] Running ablation: $bench ..."

    if python3 "$ROOT/scripts/pipeline.py" \
            --embench "$bench" \
            --target "$TARGET" \
            --ablation \
            "${EXTRA_ARGS[@]}" 2>&1; then

        # Append this benchmark's ablation table to master
        ABL_FILE="$RESULTS_DIR/$bench/ablation/ablation.txt"
        if [[ -f "$ABL_FILE" ]]; then
            cat "$ABL_FILE" >> "$MASTER"
            echo >> "$MASTER"
        fi
        (( PASSED++ )) || true
    else
        echo "  WARNING: $bench failed — skipping" >&2
        (( FAILED++ )) || true
        FAILED_NAMES+=("$bench")
    fi
done

# ── summary footer ────────────────────────────────────────────────────────────
{
    printf '=%.0s' {1..70}; echo
    echo "  SUMMARY: $PASSED/$TOTAL benchmarks completed"
    [[ ${#FAILED_NAMES[@]} -gt 0 ]] && echo "  FAILED : ${FAILED_NAMES[*]}"
    printf '=%.0s' {1..70}; echo
} | tee -a "$MASTER"

echo
echo "Master report: $MASTER"
