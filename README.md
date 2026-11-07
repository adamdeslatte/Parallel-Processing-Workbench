# starving-philosophers

Dot product, fill array, and Monte Carlo estimation of pi, implemented in serial and with
`std::thread`, MPI, and OpenMP. The serial program is the source of truth, and
each parallel implementation is tested against it.

## Setup

Install [Docker Desktop](https://www.docker.com/products/docker-desktop/) and
make sure it's running. Everything builds and runs in the container, so you
don't need a compiler or MPI on your own machine. Edit the code on your machine
as usual, since the repo is mounted into the container.

## Usage

```sh
make                     # build everything that is ready
make docker-test         # compare thread, mpi, and openmp against serial
make docker-test-thread  # compare one (also docker-test-mpi, docker-test-openmp)
make docker-run          # run everything that is ready on the generated input
make docker-run-serial   # run one (also docker-run-thread, ...)
make docker-bench        # compare running times
make docker-shell        # open a shell in the container
make docker-clean        # remove build/
```

Settings can be overridden. The defaults are `N=100000`, `SEED=42`, and `NP=4`:

```sh
make docker-test N=1000000 SEED=7 NP=8
```

An implementation with an empty `.cpp` file shows as `SKIP`. GitHub Actions runs
`make docker-test` on every push and pull request.

## What each implementation must do

Read the same stdin as `serial.cpp` and print the same three lines: the dot
product, the Monte Carlo estimate, and the filled array. `NP` reaches each
program differently:

| Program  | How it gets `NP`                       |
|----------|----------------------------------------|
| `thread` | `argv[1]`                              |
| `openmp` | `OMP_NUM_THREADS`                      |
| `mpi`    | `mpirun -np`, and only rank 0 prints   |

The dot product must match serial within a relative tolerance of 2e-5, the
Monte Carlo estimate within 0.22, and the filled array exactly. The Monte Carlo
tolerance is three standard deviations, so a correct program occasionally fails
by chance. Rerun before debugging.

To appear in `make docker-bench`, an implementation must also time its sections
with `Timer` from `timing.h`, as `serial.cpp` does. In `mpi`, only rank 0 reports,
and each section should end with an `MPI_Barrier` so the slowest rank is counted.

## Comparing running times

`make docker-bench` runs each implementation `REPS` times (5 by default) and
prints the median time of each section, with its speedup over serial. Input
parsing isn't timed, since it's serial everywhere and would hide any speedup.
The default input is too small to measure, so use a large one:

```sh
make docker-bench N=10000000 NP=8
```

Only compare times taken on the same machine, and close other heavy programs
first.
