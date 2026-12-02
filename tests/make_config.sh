#!/usr/bin/env bash
# Prints a config for the program. It starts from FILE with --base, and from
# the defaults below otherwise. Each KEY=VALUE argument then replaces the line
# for KEY, or adds one if there isn't one. With no arguments, FILE is printed
# unchanged, so invalid configs reach the program exactly as written.
#
# Usage: make_config.sh [--base FILE] [KEY=VALUE...]
set -euo pipefail

defaults='WORKLOAD DOT
MODE SEQUENTIAL
SIZE 1000000
THREADS 4
PROCESSES 4
SCHEDULE STATIC
CHUNK 1000
SEED 12345
REPETITIONS 5'

if [[ ${1:-} == --base ]]; then
    base=$2
    shift 2
    if [[ $# -eq 0 ]]; then
        exec cat "$base"
    fi
    text=$(cat "$base")
else
    text=$defaults
fi

settings=""
for arg in "$@"; do
    if [[ ! $arg =~ ^[A-Z_]+=[^[:space:]]+$ ]]; then
        echo "make_config.sh: expected KEY=VALUE, got '$arg'" >&2
        exit 1
    fi
    settings+="$arg"$'\n'
done

# Replaces the first line for each key and drops any repeats of it, then adds
# keys the config didn't have, in the order given.
awk -v settings="$settings" '
    BEGIN {
        count = split(settings, lines, "\n")
        for (i = 1; i <= count; i++) {
            if (lines[i] == "") continue
            key = substr(lines[i], 1, index(lines[i], "=") - 1)
            if (!(key in value)) order[++keys] = key
            value[key] = substr(lines[i], index(lines[i], "=") + 1)
        }
    }
    {
        key = $1
        sub(/\r$/, "", key)
        if (key in value) {
            if (!(key in written)) print key " " value[key]
            written[key] = 1
            next
        }
        print
    }
    END {
        for (i = 1; i <= keys; i++) {
            if (!(order[i] in written)) print order[i] " " value[order[i]]
        }
    }
' <<< "$text"
