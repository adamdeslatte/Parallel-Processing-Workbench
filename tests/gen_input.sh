#!/usr/bin/env bash
# Prints a test case in the format serial.cpp reads from stdin:
# N, followed by N values for each of the two vectors.
# Usage: gen_input.sh N SEED
set -euo pipefail

# Uses the MINSTD generator rather than awk's rand(), because mawk (the awk on
# Ubuntu) ignores srand() and would give different input on every run. The
# product stays below 2^53, so it is exact on any awk.
awk -v n="$1" -v seed="$2" 'BEGIN {
  m = 2147483647
  state = seed % (m - 1) + 1
  print n
  for (i = 0; i < 2 * n; i++) {
    state = state * 16807 % m
    printf "%.6f\n", 2 * state / m - 1
  }
}'
