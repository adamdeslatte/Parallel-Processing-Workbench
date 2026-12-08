#!/usr/bin/env bash
# Runs TRACE mode for STD_THREAD, OPENMP, and MPI on a small input, so the
# log of which worker got which range fits on screen. MODEL=X traces only X.
# Other KEY=VALUE arguments replace the small defaults below. With --base FILE,
# runs start from FILE instead, and the small defaults aren't applied. A failed
# run doesn't stop the others, but the script exits nonzero at the end.
#
# Each run's config and output are saved as build/trace_MODEL.txt and .out.
#
# Usage: trace_demo.sh [--base FILE] [KEY=VALUE...]
set -uo pipefail

build=build
status=0

# One measured run is enough, since TRACE logs only the warm-up. CYCLIC with a
# chunk smaller than SIZE / THREADS gives every worker several ranges.
args=(SIZE=20 THREADS=3 PROCESSES=3 SCHEDULE=CYCLIC CHUNK=4 REPETITIONS=1)
if [[ ${1:-} == --base ]]; then
    args=(--base "$2")
    shift 2
fi

models=(STD_THREAD OPENMP MPI)
for arg in "$@"; do
    case $arg in
        MODEL=*) models=("${arg#MODEL=}") ;;
        MODE=*) ;;
        *) args+=("$arg") ;;
    esac
done

for model in "${models[@]}"; do
    name=$build/trace_${model,,}
    if ! tests/make_config.sh "${args[@]}" MODE=TRACE MODEL=$model > $name.txt; then
        exit 1
    fi

    echo "== TRACE / $model =="
    tests/launch.sh $name.txt 2>&1 | tee $name.out
    # The program exits 0 for config errors, so check its STATUS too.
    if [[ ${PIPESTATUS[0]} -ne 0 ]] || ! grep -qx 'STATUS: OK' $name.out; then
        status=1
    fi
    echo
done

exit $status
