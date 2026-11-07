#!/usr/bin/env bash
# Prints the median time of each section for each implementation, with its
# speedup over serial. Reads the DIR/NAME.times files written by make bench.
# Usage: bench_report.sh DIR NAME...
set -euo pipefail

dir=$1
shift

median_ms() {
  awk -v section="$2" '$2 == section { print $3 * 1000 }' "$1" | sort -g |
    awk '{ v[NR] = $1 } END { if (NR) print v[int((NR + 1) / 2)] }'
}

printf '\n%-12s %-8s %12s %9s\n' section program 'median ms' speedup
for section in fill dot monte_carlo; do
  base=$(median_ms "$dir/serial.times" "$section")
  for name in "$@"; do
    ms=$(median_ms "$dir/$name.times" "$section")
    if [ -z "$ms" ]; then
      printf '%-12s %-8s %12s\n' "$section" "$name" 'not timed'
    else
      awk -v section="$section" -v name="$name" -v ms="$ms" -v base="${base:-0}" \
        'BEGIN { printf "%-12s %-8s %12.3f %8.2fx\n", section, name, ms, (ms > 0 ? base / ms : 0) }'
    fi
  done
done
