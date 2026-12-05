#!/usr/bin/env bash
# Runs build/prog with CONFIG on stdin. Modes that need MPI (MPI, COMPARE, and
# TRACE with MODEL MPI) start under mpirun with PROCESSES ranks. Every other mode runs as a single
# process.
#
# NP overrides the rank count, so tests can launch with a count that doesn't
# match the config. NP=0 runs without mpirun, even for an MPI mode. Counts
# above MAX_NP (64 by default) launch one rank instead. Until the program
# uses MPI, it always runs as a single process.
#
# Usage: [NP=n] [MAX_NP=n] launch.sh CONFIG
set -euo pipefail

config=$1
prog=build/prog

# Prints the first value given for KEY. The program itself rejects duplicate
# keys, so the choice only decides how to launch it.
field() {
    awk -v key="$1" '{ sub(/\r$/, "") } $1 == key { print $2; exit }' "$config"
}

mode=$(field MODE)

if [[ -n ${NP:-} ]]; then
    np=$NP
elif [[ $mode == MPI || $mode == COMPARE ||
        ($mode == TRACE && $(field MODEL) == MPI) ]]; then
    np=$(field PROCESSES)
else
    np=0
fi

# A missing, malformed, or huge PROCESSES still launches one rank, so the
# program can report the problem itself instead of mpirun failing first or
# starting thousands of processes.
max_np=${MAX_NP:-64}
if [[ ! $np =~ ^[0-9]+$ ]] || ((10#$np > max_np)); then
    np=1
fi
np=$((10#$np))

# A program that doesn't use MPI yet doesn't link the MPI library. Started
# under mpirun, it would run as several separate copies that each print, so
# run it as one process instead.
if ! ldd "$prog" | grep -q libmpi; then
    np=0
fi

# Without --bind-to none, Open MPI pins each of 2 ranks to a single CPU, so
# rank 0's std::thread and OpenMP threads in COMPARE would share one core.
if ((np > 0)); then
    exec mpirun --bind-to none -np "$np" "$prog" < "$config"
else
    exec "$prog" < "$config"
fi

