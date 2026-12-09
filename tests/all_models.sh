#!/usr/bin/env bash
# Runs LOOP, then DOT, then PI, each in SEQUENTIAL, STD_THREAD, OPENMP, and
# MPI, printing every report and then a summary of every run. WORKLOADS, if
# set, picks which workloads to run instead, e.g. WORKLOADS=DOT. Arguments are
# passed to make_config.sh, so every run starts from the same config, with
# WORKLOAD and MODE set for that run. A failed run doesn't stop the others,
# but the script exits nonzero at the end.
#
# Each run's config and output are saved as build/all_models_WORKLOAD_MODE.txt
# and .out.
#
# Usage: [WORKLOADS="LOOP DOT PI"] all_models.sh [--base FILE] [KEY=VALUE...]
set -uo pipefail

build=build
status=0
rows=()

# Prints the value of report line KEY in FILE.
field() {
    awk -v key="$1:" '$1 == key { print $2; exit }' "$2"
}

for workload in ${WORKLOADS:-LOOP DOT PI}; do
    for mode in SEQUENTIAL STD_THREAD OPENMP MPI; do
        name=$build/all_models_${workload,,}_${mode,,}
        if ! tests/make_config.sh "$@" WORKLOAD=$workload MODE=$mode > $name.txt; then
            exit 1
        fi

        echo "== $workload / $mode =="
        tests/launch.sh $name.txt 2>&1 | tee $name.out
        code=${PIPESTATUS[0]}
        echo

        valid=$(field VALID $name.out)
        if [[ $(field STATUS $name.out) != OK ]]; then
            valid=$(field STATUS $name.out)
        fi
        if [[ $code -ne 0 || $valid != YES ]]; then
            status=1
            valid=${valid:-EXIT_$code}
        fi
        times="$(field AVG_TIME_MS $name.out) $(field BEST_TIME_MS $name.out)"
        times+=" $(field WORST_TIME_MS $name.out)"
        rows+=("$workload $mode ${valid:-?} $times")
    done
done

echo "== SUMMARY =="
# SPEEDUP is the workload's SEQUENTIAL average divided by this model's, so
# below 1 means the model was slower than sequential. SEQUENTIAL runs first
# for each workload.
printf '%s\n' "${rows[@]}" | awk '
    BEGIN { printf "%-8s %-11s %-16s %12s %12s %12s %9s\n", "WORKLOAD", "MODEL", "VALID", "AVG_MS", "BEST_MS", "WORST_MS", "SPEEDUP" }
    {
        if ($2 == "SEQUENTIAL") sequential = $4
        printf "%-8s %-11s %-16s", $1, $2, $3
        for (i = 4; i <= 6; i++) {
            if ($i == "") printf " %12s", "-"
            else printf " %12.4f", $i
        }
        if ($4 == "" || sequential == "" || $4 == 0) printf " %9s", "-"
        else printf " %9.3g", sequential / $4
        printf "\n"
    }'

exit $status
