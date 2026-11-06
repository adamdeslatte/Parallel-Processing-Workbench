# starving-philosophers

Dot product and Monte Carlo estimation of pi, implemented in serial and with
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

Read the same stdin as `serial.cpp` and print the same two lines: the dot
product, then the Monte Carlo estimate. `NP` reaches each program differently:

| Program  | How it gets `NP`                       |
|----------|----------------------------------------|
| `thread` | `argv[1]`                              |
| `openmp` | `OMP_NUM_THREADS`                      |
| `mpi`    | `mpirun -np`, and only rank 0 prints   |

The dot product must match serial within a relative tolerance of 2e-5, and the
Monte Carlo estimate within 0.22. That tolerance is three standard deviations,
so a correct program occasionally fails by chance. Rerun before debugging.
