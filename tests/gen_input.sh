#!/usr/bin/env bash
# Prints a test case in the format serial.cpp reads from stdin:
# N, followed by N values for each of the two vectors.
# Usage: gen_input.sh N SEED
set -euo pipefail

awk -v n="$1" -v seed="$2" 'BEGIN {
  srand(seed)
  print n
  for (i = 0; i < 2 * n; i++) printf "%.6f\n", 2 * rand() - 1
}'
