# Test cases

Run every case with `make docker-test`, or some of them with
`make docker-test CASES="tests/cases/pi_mpi.txt tests/cases/race_pi.txt"`.

Each case in `cases/` is:

- `NAME.txt`, the input: a config piped to `build/prog`. For `race_pi`, it is
  instead the race demo's `SIZE THREADS SEED` arguments.
- `NAME.expect`, the expected output: the status, worker count, checksum, and
  validation result. Every line must appear in the output exactly.
- `NAME.np`, optional: the number of MPI ranks to launch, when it should differ
  from `PROCESSES`.

A case also fails if the program exits nonzero or runs longer than 60 seconds,
which catches MPI ranks that hang. Each case's output is saved as
`build/NAME.out`.

Every expected checksum was checked against a `SEQUENTIAL` run of the same
workload, size, and seed, which is the source of truth. Unless a row says
otherwise, cases use `SEED 12345`. Checksums are the inside-circle count for
PI, the dot product × 10^6 rounded for DOT, and the index-weighted sum of the
array for LOOP.

## Loop workload

| Case | Input | Status | Checksum | Validation | Verifies |
|------|-------|--------|----------|------------|----------|
| `loop_small_sequential` | SEQUENTIAL, SIZE 10 | OK | 88 | YES | The reference LOOP formula on a tiny array |
| `loop_small_std_thread` | STD_THREAD, SIZE 100, 4 threads, CYCLIC chunk 7 | OK | 8383 | YES | Threads fill a small array that 4 × 7 doesn't divide evenly |
| `loop_small_mpi` | MPI, SIZE 1003, 3 ranks, STATIC | OK | 838842 | YES | MPI fills uneven blocks and combines them into the full array |
| `loop_large_std_thread` | STD_THREAD, SIZE 10,000,000, 4 threads, STATIC | OK | 83333338333333 | YES | Threads at scale on the LOOP formula (values cycle with period `M`) |
| `loop_large_openmp` | OPENMP, SIZE 10,000,000, 4 threads, DYNAMIC chunk 1000 | OK | 83333338333333 | YES | OpenMP at scale with dynamic chunks |
| `loop_large_mpi` | MPI, SIZE 10,000,000, 4 ranks, CYCLIC chunk 1000 | OK | 83333338333333 | YES | MPI at scale with round-robin chunks |

## Dot product

| Case | Input | Status | Checksum | Validation | Verifies |
|------|-------|--------|----------|------------|----------|
| `dot_small_sequential` | SEQUENTIAL, SIZE 10 | OK | 1144717 | YES | The reference dot product on a tiny input |
| `dot_small_openmp` | OPENMP, SIZE 100, 4 threads, STATIC | OK | 2463754 | YES | OpenMP reduction on a small input |
| `dot_small_mpi` | MPI, SIZE 1003, 3 ranks, DYNAMIC chunk 7 | OK | 3243518 | YES | Coordinator hands out chunks to 2 workers and the sums combine |
| `dot_large_std_thread` | STD_THREAD, SIZE 10,000,000, 4 threads, DYNAMIC chunk 1000 | OK | 67472415 | YES | Thread partial sums at scale stay within the floating-point tolerance |
| `dot_large_openmp` | OPENMP, SIZE 10,000,000, 4 threads, CYCLIC chunk 1000 | OK | 67472415 | YES | OpenMP reduction at scale stays within tolerance |
| `dot_large_mpi` | MPI, SIZE 10,000,000, 4 ranks, STATIC | OK | 67472415 | YES | `MPI_Allreduce` at scale stays within tolerance |

## Monte Carlo pi

| Case | Input | Status | Checksum | Validation | Verifies |
|------|-------|--------|----------|------------|----------|
| `pi_std_thread` | STD_THREAD, SIZE 1,000,000, 4 threads, CYCLIC chunk 1000, SEED 7 | OK | 786239 | YES | Thread inside counts sum exactly, with a different seed |
| `pi_openmp` | OPENMP, SIZE 1,000,000, 4 threads, DYNAMIC chunk 1000 | OK | 785884 | YES | OpenMP count reduction is exact |
| `pi_mpi` | MPI, SIZE 5,000,000, 4 ranks, STATIC, SEED 99 | OK | 3930446 | YES | MPI count reduction is exact, and RESULT is about 3.144 |

## Invalid input

| Case | Input | Status | Checksum | Validation | Verifies |
|------|-------|--------|----------|------------|----------|
| `invalid_size_letters` | `SIZE abc` | INVALID_INPUT | — | — | Non-numeric values are rejected |
| `invalid_unknown_workload` | `WORKLOAD SORT` | INVALID_INPUT | — | — | Unknown workload names are rejected |
| `invalid_missing_seed` | No `SEED` line | INVALID_INPUT | — | — | Every required field must be present |

## Thread and process count edge cases

| Case | Input | Status | Checksum | Validation | Verifies |
|------|-------|--------|----------|------------|----------|
| `edge_one_thread` | STD_THREAD DOT, SIZE 1003, 1 thread, CYCLIC chunk 7 | OK | 3243518 | YES | A single worker still covers every chunk |
| `edge_more_threads_than_work` | STD_THREAD LOOP, SIZE 3, 8 threads | OK | 11 | YES | Threads with no elements contribute nothing and nothing breaks |
| `edge_mpi_dynamic_one_rank` | MPI DOT, 1 rank, DYNAMIC | INVALID_INPUT | — | — | DYNAMIC MPI needs a coordinator and at least one worker |
| `edge_mpi_process_mismatch` | MPI DOT, PROCESSES 4, launched on 2 ranks (`.np`) | INVALID_INPUT | — | — | `PROCESSES` must match the launched rank count, and every rank exits instead of hanging |

## Scheduling

All nine use DOT, SIZE 1003, 3 threads or ranks, and chunk 7, so the size
divides evenly by neither. Every one must give the same checksum as
`SEQUENTIAL`, whatever the schedule.

| Case | Input | Status | Checksum | Validation | Verifies |
|------|-------|--------|----------|------------|----------|
| `sched_std_thread_static` | STD_THREAD, STATIC | OK | 3243518 | YES | Contiguous blocks, with the remainder handled |
| `sched_std_thread_cyclic` | STD_THREAD, CYCLIC | OK | 3243518 | YES | Round-robin chunks, including a short last chunk |
| `sched_std_thread_dynamic` | STD_THREAD, DYNAMIC | OK | 3243518 | YES | The mutex-guarded chunk counter hands out every chunk once |
| `sched_openmp_static` | OPENMP, STATIC | OK | 3243518 | YES | `schedule(static)` through `omp_set_schedule` |
| `sched_openmp_cyclic` | OPENMP, CYCLIC | OK | 3243518 | YES | `schedule(static, 7)` |
| `sched_openmp_dynamic` | OPENMP, DYNAMIC | OK | 3243518 | YES | `schedule(dynamic, 7)` |
| `sched_mpi_static` | MPI, STATIC | OK | 3243518 | YES | Contiguous blocks per rank |
| `sched_mpi_cyclic` | MPI, CYCLIC | OK | 3243518 | YES | Round-robin chunks per rank |
| `sched_mpi_dynamic` | MPI, DYNAMIC | OK | 3243518 | YES | Rank 0 coordinates and 2 worker ranks request chunks (`WORKERS: 2`) |

## Trace mode

All three trace PI with SIZE 20, 3 workers, and CYCLIC chunks of 4, small
enough to check the whole assignment. The expected output includes each
worker's ranges and partial count, which must add up to the final value.
Lines from different workers may print in any order.

| Case | Input | Status | Checksum | Validation | Verifies |
|------|-------|--------|----------|------------|----------|
| `trace_std_thread` | TRACE, MODEL STD_THREAD | OK | 15 | YES | Threads 0–2 get ranges [0, 3] + [12, 15], [4, 7] + [16, 19], and [8, 11], with partials 6, 6, 3 reducing to 15 |
| `trace_openmp` | TRACE, MODEL OPENMP | OK | 15 | YES | The same assignment and partials for the OpenMP team |
| `trace_mpi` | TRACE, MODEL MPI | OK | 15 | YES | The same assignment and partials for ranks 0–2, combined by `MPI_Allreduce` |

## Race condition

| Case | Input | Status | Checksum | Validation | Verifies |
|------|-------|--------|----------|------------|----------|
| `race_pi` | Race demo, SIZE 20000, 4 threads, SEED 42 | — | Inside: 15729 | Racy count 4994 (10735 lost), fixed count 15729 (0 lost) | The unsynchronized shared counter loses updates, by the same amount every run, and `fetch_add` fixes it to match `SEQUENTIAL` |

The race demo forces every thread to read the shared counter before any
writes it back, so the lost updates are the same every run and the test can
expect an exact count. See "Race condition demo" in the top-level README.
