#!/usr/bin/env bash
# Writes the test cases in tests/cases: every workload in every mode and
# schedule, plus invalid configs and launches. Run it with make docker-cases
# after changing it, and commit the cases it writes.
set -euo pipefail

# The modes the program runs, matching SUPPORTED_MODES in src/main.cpp. Runs
# that need anything else are saved as unbuilt_ cases expecting
# STATUS: UNSUPPORTED_MODE. COMPARE needs all four models. Add MPI here once
# it works, then run make docker-cases.
FINISHED=(SEQUENTIAL STD_THREAD OPENMP MPI)

dir=tests/cases
mkdir -p "$dir"
rm -f "$dir"/valid_* "$dir"/unbuilt_* "$dir"/bad_* "$dir"/ok_*

# Prints a config. Arguments change the defaults: KEY=VALUE sets a field,
# -KEY removes it, and +LINE adds a raw line.
config() {
    local lines=("WORKLOAD DOT" "MODE MPI" "SIZE 1003" "THREADS 3" "PROCESSES 3"
                 "SCHEDULE CYCLIC" "CHUNK 7" "SEED 12345" "REPETITIONS 2")
    local arg i key found
    for arg in "$@"; do
        case $arg in
            -*)
                for i in "${!lines[@]}"; do
                    if [[ ${lines[i]%% *} == "${arg#-}" ]]; then unset 'lines[i]'; fi
                done
                ;;
            +*)
                lines+=("${arg#+}")
                ;;
            *=*)
                key=${arg%%=*} found=no
                for i in "${!lines[@]}"; do
                    if [[ ${lines[i]%% *} == "$key" ]]; then lines[i]="$key ${arg#*=}" found=yes; fi
                done
                if [[ $found == no ]]; then lines+=("$key ${arg#*=}"); fi
                ;;
        esac
    done
    printf '%s\n' "${lines[@]}"
}

# Reads a config on stdin and saves it as case NAME, expecting each later
# argument as an output line. NP, if set, is saved as the case's launch count.
save() {
    local name=$1
    shift
    cat > "$dir/$name.txt"
    printf '%s\n' "$@" > "$dir/$name.expect"
    if [[ -n ${NP:-} ]]; then echo "$NP" > "$dir/$name.np"; fi
}

lower() { tr '[:upper:]' '[:lower:]' <<< "$1"; }

# Whether a mode or model is in FINISHED. COMPARE counts as finished once all
# four models are.
finished() {
    if [[ $1 == COMPARE ]]; then
        finished SEQUENTIAL && finished STD_THREAD && finished OPENMP && finished MPI
    else
        [[ " ${FINISHED[*]} " == *" $1 "* ]]
    fi
}

# Reads a valid config on stdin and saves it as valid_NAME, expecting a
# successful run, if MODEL is finished. Otherwise it's saved as unbuilt_NAME,
# expecting UNSUPPORTED_MODE.
save_run() {
    if finished "$2"; then
        save "valid_$1" "STATUS: OK" "VALID: YES"
    else
        save "unbuilt_$1" "STATUS: UNSUPPORTED_MODE"
    fi
}

# Every workload, mode, and schedule, at a size that doesn't divide evenly.
for workload in LOOP DOT PI; do
    w=$(lower $workload)
    config WORKLOAD=$workload MODE=SEQUENTIAL | save_run ${w}_sequential SEQUENTIAL
    for schedule in STATIC CYCLIC DYNAMIC; do
        s=$(lower $schedule)
        for mode in STD_THREAD OPENMP MPI COMPARE; do
            config WORKLOAD=$workload MODE=$mode SCHEDULE=$schedule |
                save_run ${w}_$(lower $mode)_$s $mode
        done
    done
done

# Unusual but valid layouts, using OpenMP so they run now.
config MODE=OPENMP | tac | save ok_reordered "STATUS: OK" "VALID: YES"
config MODE=OPENMP | sed 's/$/\r/' | save ok_crlf "STATUS: OK" "VALID: YES"
{ echo; config MODE=OPENMP; echo; } | save ok_blank_lines "STATUS: OK" "VALID: YES"
config MODE=OPENMP SIZE=1 THREADS=8 | save ok_more_workers_than_work "STATUS: OK" "VALID: YES"
config MODE=OPENMP SEED=18446744073709551615 | save ok_max_seed "STATUS: OK" "VALID: YES"
config MODE=COMPARE PROCESSES=2 THREADS=1 | save_run compare_two_ranks COMPARE
config MODE=TRACE MODEL=OPENMP | save unbuilt_trace "STATUS: UNSUPPORTED_MODE"

# Bad configs, run on 3 ranks, so every rank must take the error path. These
# statuses don't depend on which models are finished, because the program
# must check the config and launch before checking whether the mode exists.
invalid="STATUS: INVALID_INPUT"
printf '' | save bad_empty "$invalid"
config -SEED | save bad_missing_seed "$invalid"
config "+SIZE 5" | save bad_duplicate_size "$invalid"
config "+COLOR RED" | save bad_unknown_key "$invalid"
config "SIZE=10 20" | save bad_extra_token "$invalid"
config SIZE= | save bad_missing_value "$invalid"
config | sed 's/^MODE/mode/' | save bad_lowercase_key "$invalid"
for pair in letters:abc trailing:12abc zero:0 negative:-5 plus:+5 \
            overflow:99999999999999999999; do
    config SIZE=${pair#*:} | save bad_size_${pair%%:*} "$invalid"
done
config THREADS=0 | save bad_threads_zero "$invalid"
config PROCESSES=0 | save bad_processes_zero "$invalid"
config CHUNK=0 | save bad_chunk_zero "$invalid"
config REPETITIONS=0 | save bad_repetitions_zero "$invalid"
config SEED=-1 | save bad_seed_negative "$invalid"
config WORKLOAD=SORT | save bad_workload "$invalid"
config SCHEDULE=GUIDED | save bad_schedule "$invalid"
config MODE=TRACE | save bad_trace_without_model "$invalid"
config MODE=OPENMP MODEL=OPENMP | save bad_model_without_trace "$invalid"
config MODE=TRACE MODEL=SEQUENTIAL | save bad_trace_model "$invalid"
config MODE=GPU | save bad_mode "STATUS: UNSUPPORTED_MODE"

# Valid configs started the wrong way.
unsupported="STATUS: UNSUPPORTED_MODE"
config PROCESSES=4 | NP=2 save bad_process_mismatch "$unsupported"
config | NP=0 save bad_mpi_without_launcher "$unsupported"
config MODE=COMPARE | NP=0 save bad_compare_without_launcher "$unsupported"
# Without MPI, the program can't tell it was started on several ranks.
if finished MPI; then
    config MODE=SEQUENTIAL | NP=2 save bad_sequential_on_two_ranks "$unsupported"
    config MODE=OPENMP | NP=3 save bad_openmp_on_three_ranks "$unsupported"
fi
