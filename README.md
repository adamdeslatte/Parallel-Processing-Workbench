# starving-philosophers

Runs three workloads (LOOP, DOT, and PI) sequentially and in parallel with
`std::thread`, OpenMP, and MPI, checks each against the sequential result, and
compares their running times. A config on stdin picks the workload and mode.

| Mode         | Status                                                       |
|--------------|--------------------------------------------------------------|
| `SEQUENTIAL` | Finished                                                     |
| `OPENMP`     | Finished                                                     |
| `STD_THREAD` | Implemented with STATIC, CYCLIC, and DYNAMIC scheduling |
| `MPI`        | Implemented with STATIC, CYCLIC, and DYNAMIC scheduling |
| `COMPARE`    | Not implemented yet                                          |
| `TRACE`      | Implemented for `STD_THREAD`, `OPENMP`, and `MPI` models     |

`COMPARE` currently reports `STATUS: UNSUPPORTED_MODE`. `TRACE` logs the
warm-up run of `MODEL`; the timed trials run without logging.

The program performs one unmeasured warm-up followed by REPETITIONS
measured runs. It reports RESULT, CHECKSUM, average/best/worst elapsed
times in milliseconds, individual trial times, and VALID: YES or NO.
Input generation, validation, and printing are excluded from timing.
Timing uses `std::chrono::steady_clock` and includes workload execution,
thread synchronization, and result/checksum calculation. OpenMP reports
the actual team size in `WORKERS`.

For MPI, all ranks participate in every trial and synchronize immediately
before timing. Each reported trial is the maximum elapsed time across ranks;
workload communication and rank 0's result/checksum calculation are included.
MPI initialization, finalization, and timing-statistic collection are excluded.
Only rank 0 computes the sequential reference, validates, and prints reports.
MPI reports p workers for STATIC/CYCLIC and p - 1 for DYNAMIC, which requires
at least two ranks. PROCESSES must match the launched MPI communicator size.

## Setup

Install [Docker Desktop](https://www.docker.com/products/docker-desktop/) and
make sure it's running. Everything builds and runs in the container, so you
don't need a compiler or MPI on your own machine. Edit the code on your machine
as usual, since the repo is mounted into the container.

## Running

`make docker-run` builds the program and runs it. Set any config field on the
command line, and the rest keep their defaults:

```sh
make docker-run                                    # DOT, SEQUENTIAL, SIZE 1000000
make docker-run MODE=OPENMP WORKLOAD=PI THREADS=8
make docker-run MODE=OPENMP SCHEDULE=DYNAMIC CHUNK=500 REPETITIONS=10
make docker-run MODE=STD_THREAD WORKLOAD=LOOP SCHEDULE=CYCLIC CHUNK=100
```

| Field         | Default      | Values                                                    |
|---------------|--------------|-----------------------------------------------------------|
| `WORKLOAD`    | `DOT`        | `LOOP`, `DOT`, `PI`                                       |
| `MODE`        | `SEQUENTIAL` | `SEQUENTIAL`, `STD_THREAD`, `OPENMP`, `MPI`, `COMPARE`, `TRACE` |
| `MODEL`       | none         | `STD_THREAD`, `OPENMP`, `MPI`. Required for `TRACE` only  |
| `SIZE`        | `1000000`    | Iterations, elements, or points                           |
| `THREADS`     | `4`          | `std::thread` or OpenMP threads                           |
| `PROCESSES`   | `4`          | MPI ranks                                                 |
| `SCHEDULE`    | `STATIC`     | `STATIC`, `CYCLIC`, `DYNAMIC`                             |
| `CHUNK`       | `1000`       | Chunk size for `CYCLIC` and `DYNAMIC`                     |
| `SEED`        | `12345`      | Base random seed                                          |
| `REPETITIONS` | `5`          | Timed runs to average                                     |

To run a config file, pass `CONFIG`. Fields on the command line still override
it, and with none the file reaches the program exactly as written, mistakes
included:

```sh
make docker-run CONFIG=tests/cases/bad_size_zero.txt
make docker-run CONFIG=tests/cases/valid_dot_openmp_static.txt SIZE=10000000
```

To type a config yourself, run `make docker-input`, enter the lines, then
press Ctrl-D on a new line. It also reads a piped file, as in
`make docker-input < my_config.txt`.

The configs that ran are saved as `build/run.txt` and `build/input.txt`.
MPI runs start under `mpirun --bind-to none` with `PROCESSES` ranks.
SEQUENTIAL, STD_THREAD, and OPENMP require one process. `tests/launch.sh`
selects the launch command from the mode. `NP=n` overrides the launch rank
count, and `NP=0` runs without `mpirun`.

Other targets:

```sh
make                 # build build/prog without running it
make docker-all-models  # run every workload in every model, see below
make docker-small    # the same on a tiny input, where sequential is fastest
make docker-trace    # show TRACE mode for each model on a small input, see below
make docker-race     # run the race condition demo, see below
make docker-shell    # open a shell in the container
make docker-clean    # remove build/
```

In `make docker-shell`, the same targets work without the `docker-` prefix,
e.g. `make run MODE=OPENMP`.

### Every workload in every model

`make docker-all-models` runs LOOP, then DOT, then PI, each in `SEQUENTIAL`,
`STD_THREAD`, `OPENMP`, and `MPI`, prints all twelve reports, and ends with a
summary:

```text
== SUMMARY ==
WORKLOAD MODEL       VALID                  AVG_MS      BEST_MS     WORST_MS   SPEEDUP
LOOP     SEQUENTIAL  YES                    2.5825       2.5183       2.6554         1
LOOP     STD_THREAD  YES                    1.8154       1.7715       1.8457      1.42
...
PI       MPI         YES                    0.8344       0.7731       0.9433      3.53
```

`SPEEDUP` is the workload's `SEQUENTIAL` average time divided by the model's,
so above 1 means faster than sequential and below 1 means slower.

It takes the same fields and `CONFIG` as `make docker-run`, applied to every
run, except that it sets `WORKLOAD` and `MODE` itself:

```sh
make docker-all-models SIZE=10000000 THREADS=8 PROCESSES=8
make docker-all-models SCHEDULE=DYNAMIC CHUNK=500
make docker-all-models CONFIG=tests/cases/valid_dot_mpi_cyclic.txt
```

A run that fails shows its status, such as `NO` or `INVALID_INPUT`, in the
`VALID` column. The remaining runs still go, and the target exits nonzero at
the end. Each run's config and output are saved as
`build/all_models_WORKLOAD_MODE.txt` and `.out`. The loop is in
`tests/all_models.sh`.

### When sequential is faster

`make docker-small` is `make docker-all-models` with `SIZE 100` and
`REPETITIONS 10`. With so little work, starting threads, forking an OpenMP
team, and passing MPI messages cost more than the work itself, so every
parallel model is slower than sequential:

```text
WORKLOAD MODEL       VALID                  AVG_MS      BEST_MS     WORST_MS   SPEEDUP
LOOP     SEQUENTIAL  YES                    0.0003       0.0003       0.0003         1
LOOP     STD_THREAD  YES                    0.0893       0.0768       0.1020   0.00294
LOOP     OPENMP      YES                    0.0017       0.0016       0.0025     0.153
LOOP     MPI         YES                    0.0020       0.0013       0.0049     0.129
...
```

`STD_THREAD` is slowest because it creates and joins new threads on every
run, while OpenMP reuses its thread pool and the MPI ranks are already
running. Fields override the defaults, and `CONFIG` skips them:

```sh
make docker-small SIZE=10 THREADS=8
```

### Trace demo

`make docker-trace` runs `TRACE` mode for `STD_THREAD`, `OPENMP`, and `MPI`
on an input small enough to read: DOT with `SIZE 20`, 3 threads or ranks,
`CYCLIC` chunks of 4, and 1 repetition. The log shows each worker starting,
the ranges it's assigned, its partial result, and the final reduction:

```text
== TRACE / STD_THREAD ==
TRACE: CREATE thread 0
...
TRACE: START thread 0
TRACE: ASSIGN thread 0 range [0, 3]
TRACE: ASSIGN thread 0 range [12, 15]
TRACE: PARTIAL thread 0 value 0.190970984184
...
TRACE: REDUCE final value 2.01403355575
STATUS: OK
```

`MODEL` traces just one model, and other fields replace the small defaults.
`CONFIG` works as in `make docker-run`, though the small defaults are then
skipped:

```sh
make docker-trace MODEL=MPI
make docker-trace SCHEDULE=DYNAMIC CHUNK=2 WORKLOAD=PI
```

Each run's config and output are saved as `build/trace_MODEL.txt` and `.out`.
The loop is in `tests/trace_demo.sh`. Lines from different threads or ranks
can interleave in any order, since they print concurrently.

### Without make

In `make docker-shell`, compile everything in `src/` and pipe a config in:

```sh
g++ -std=c++17 -O2 -Wall -Wextra -fopenmp -pthread src/*.cpp -o prog
./prog < tests/cases/valid_dot_openmp_static.txt
```

With no file, `./prog` waits for a config typed on the keyboard, ended with
Ctrl-D.

## Race condition demo

`demo/race.cpp` is a separate program that shows a controlled race condition
on the PI workload. It counts points inside the circle with `std::thread`
workers that share one counter, once with the race and once without it.

```sh
make docker-race                          # SIZE 100000, THREADS 4, SEED 42
make docker-race THREADS=8 SIZE=1000000   # THREADS must be at least 2
```

```text
RACE DEMO WORKLOAD: PI   SIZE: 100000  THREADS: 4  SEED: 42
SEQUENTIAL           INSIDE: 78618
PREDICTED RACY       INSIDE: 24953
STD_THREAD RACY      INSIDE: 24953  LOST: 53665
STD_THREAD FIXED     INSIDE: 78618  LOST: 0
```

The threads move in lockstep rounds, each checking one point per round. A
barrier sits between reading the shared count and writing it back, so every
thread reads before any thread writes. In the racy version, each thread that
hit stores the value it read plus one, so hits in the same round overwrite
each other and only one counts. Because the barrier forces that interleaving,
the wrong answer is the same every run, and the program predicts it ahead of
time (`PREDICTED RACY`, one per round with any hit). The fixed version keeps
the same barriers but increments with `fetch_add`, which reads and writes in
one step, so no hit is lost and it matches `SEQUENTIAL`.

The points are made the same way as in `main.cpp`, so `SEQUENTIAL` equals the
`CHECKSUM` from `make docker-run WORKLOAD=PI` with the same `SIZE` and `SEED`.
Every round waits on two barriers, so the demo is much slower than the main
program. It isn't part of `make docker-test`.

## Source files

| File                 | Purpose                                                                  |
|----------------------|--------------------------------------------------------------------------|
| `src/common.h`       | `Config` and `Data`, plus the declarations of every model's functions    |
| `src/main.cpp`       | Reads and checks the config, makes the data, runs the model, and prints the report |
| `src/sequential.cpp` | `fillArray`, `dot_product`, and `monte_carlo`, the source of truth       |
| `src/mpi.cpp`       | MPI work assignment and collective reductions for all three workloads |
| `src/openmp.cpp`     | The same three functions with OpenMP, using `schedule(runtime)`          |
| `src/threads.cpp`    | The three workloads using `std::thread`                         |
| `src/thread_scheduler.h` | Thread scheduling, joining, and partial-result reduction |
| `src/timing.cpp`     | Calculates average, best, and worst elapsed times |
| `src/validation.cpp` | Compares workload results against the sequential reference |
| `demo/race.cpp`      | Standalone race condition demo, built by `make docker-race` |

`main.cpp` checks the whole config before checking whether its mode is
supported, so a bad config reports `INVALID_INPUT` whatever its mode.
`SCHEDULE` and `CHUNK` reach the OpenMP loops through `omp_set_schedule`,
where `CYCLIC` is `static` scheduling with a chunk size. The thread functions
get them from `cfg`.

Numbers must be whole and positive, except `SEED`, which can be 0. Beyond
the size of their type, there's no upper limit, so a huge `SIZE` or
`THREADS` can run out of memory.

## Results and validation

Before the model runs, `main.cpp` fills the data from `SEED` with
`mt19937_64`. DOT gets two arrays of values in [-1, 1), and PI gets the x and
y coordinates of its points in [0, 1). Every model reads the same data.
Validation compares LOOP arrays and PI inside-circle counts exactly.
DOT uses an absolute-plus-relative tolerance because floating-point
addition order can change between models and schedules:

```text
abs(actual - expected) <= 1e-9 + 1e-9 * max(abs(actual), abs(expected))
```

| Workload | `RESULT`                     | `CHECKSUM`                              |
|----------|------------------------------|-----------------------------------------|
| `LOOP`   | Sum of the filled array      | Sum of each value × (index + 1)          |
| `DOT`    | The dot product              | The dot product × 10^6, rounded         |
| `PI`     | 4 × points inside ÷ `SIZE`   | Points inside the circle                |

Each measured run is validated against the sequential reference outside
the timed interval. `VALID: YES` means the warm-up and all measured runs
passed validation; otherwise the program prints `VALID: NO` and exits
with a nonzero status.

## Tests

```sh
make docker-test     # run every case in tests/cases
make docker-cases    # regenerate tests/cases from tests/make_cases.sh
```

To run only some cases, list them:

```sh
make docker-test CASES="tests/cases/valid_dot_openmp_static.txt tests/cases/valid_pi_openmp_dynamic.txt"
```

Each case is `NAME.txt`, a config, and `NAME.expect`, lines that must all
appear in the output. An optional `NAME.np` sets the launch rank count. A case
fails if the program exits with an error or runs for more than 60 seconds,
which catches ranks that hang on an error path. Each case's output is saved
as `build/NAME.out`.

| Prefix     | What it checks                                                                        |
|------------|---------------------------------------------------------------------------------------|
| `valid_`   | A finished model in every workload and schedule gives `STATUS: OK` and `VALID: YES`   |
| `unbuilt_` | A model that isn't finished reports `STATUS: UNSUPPORTED_MODE`                        |
| `ok_`      | Unusual but valid configs: reordered fields, Windows line endings, blank lines, and so on |
| `bad_`     | Invalid configs report the right status                                               |

The `bad_` cases check invalid input, mismatched MPI process counts,
single-rank dynamic MPI, and unsupported execution modes or launches.

GitHub Actions runs `make docker-test` on every push and pull request.

## Finishing a mode

Once a mode works, add it in two places, which must match:

- `SUPPORTED_MODES` in `src/main.cpp`
- `FINISHED` in `tests/make_cases.sh`

Then run `make docker-cases`, which turns that mode's `unbuilt_` cases into
`valid_` cases, and `make docker-test`. Commit the regenerated `tests/cases`
with the code, and update the status table above.

### STD_THREAD

`STD_THREAD` implements all three workloads in `src/threads.cpp`.
`src/thread_scheduler.h` creates and joins workers, using contiguous blocks
for STATIC, round-robin chunks for CYCLIC, and a mutex-protected chunk counter
for DYNAMIC. Each worker accumulates local results before the final reduction.
The functions use `cfg.threads`, `cfg.schedule`, and `cfg.chunk` and are already
called by `main.cpp`, which times and validates each measured run.

### Later milestones

COMPARE still needs a runner that coordinates all four models.
