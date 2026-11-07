#!/usr/bin/env bash
# Checks one implementation's output against serial's.
# Both files hold the dot product, then the pi estimate, then the filled array.
# Usage: compare.sh NAME EXPECTED ACTUAL DOT_TOL MC_TOL
set -euo pipefail

name=$1 expected=$2 actual=$3 dot_tol=$4 mc_tol=$5

read_values() {
  awk 'NF { printf "%s ", $0 } END { print "" }' "$1"
}

result=$(awk -v expected="$(read_values "$expected")" \
             -v actual="$(read_values "$actual")" \
             -v dot_tol="$dot_tol" -v mc_tol="$mc_tol" '
  function abs(x) { return x < 0 ? -x : x }
  function max(a, b) { return a > b ? a : b }
  BEGIN {
    count = split(expected, e, " ")
    if (split(actual, a, " ") != count) {
      printf "expected %d values, got: %s\n", count, actual
      exit 1
    }
    # The dot tolerance is relative, the Monte Carlo tolerance absolute.
    if (abs(e[1] - a[1]) > dot_tol * max(abs(e[1]), abs(a[1]))) {
      printf "dot product: serial=%s got=%s\n", e[1], a[1]
      exit 1
    }
    if (abs(e[2] - a[2]) > mc_tol) {
      printf "monte carlo: serial=%s got=%s\n", e[2], a[2]
      exit 1
    }
    for (i = 3; i <= count; i++) {
      if (e[i] != a[i]) {
        printf "fill: index %d: serial=%s got=%s\n", i - 3, e[i], a[i]
        exit 1
      }
    }
    printf "dot=%s pi=%s (serial: dot=%s pi=%s)\n", a[1], a[2], e[1], e[2]
  }') && status=0 || status=$?

if [ "$status" -eq 0 ]; then
  echo "PASS  $name  $result"
else
  echo "FAIL  $name  $result"
fi
exit "$status"
