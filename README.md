# starving-philosophers

## Team Members
- Carter Lewis
- Josh Fulton
- Adam Deslatte
- Mason Baxter

## Overview
Runs three workloads (LOOP, DOT, and PI) sequentially and in parallel with
`std::thread`, OpenMP, and MPI, checks each against the sequential result, and
compares their running times. A config on stdin picks the workload and mode.

### LOOP
The loop workload fills a dynamically sized array with the following formula:

For every i, data[i] = (i * i + 3 * i + 7) % M

### DOT
This workload simply calculates the dot product of two vectors, a and b.

### PI
This workload calculates an estimation of pi using a Monte Carlo estimation technique.

## Compiling
This project was developed using C++11, compiled with the following command:
```bash
mpic++ -std=c++17 -O2 -Wall -Wextra -DOMPI_SKIP_MPICXX -fopenmp -pthread src/*.cpp -o prog
```

## Instructions for running each mode and Input Format
The program takes input of the following format:
```
WORKLOAD <DOT|LOOP|PI>
MODE <COMPARE|SEQUENTIAL|STD_THREAD|OPENMP|MPI|TRACE>
SIZE <n>
THREADS <t>
PROCESSES <p>
SCHEDULE <STATIC|CYCLIC|DYNAMIC>
CHUNK <c>
SEED <s>
REPETITIONS <r>
```
- n is the size of the vector for dot and loop or the number of points in the monte carlo estimation
- t is the requested number of C++11 threads or OpenMP threads.
- p is the MPI communicator size required for MPI and comparison modes. MPI dynamic scheduling requires at least two ranks; comparison mode also requires at least two ranks. For non-MPI modes, this field is ignored.
- c is a positive chunk size for cyclic or dynamic scheduling. Static block size is determined by the workload size and worker count; CHUNK is ignored for static scheduling.
- s is the base random seed.
- r is the number of repeated timing runs. SIZE n gives the number of Monte Carlo samples for workload PI.
## Output Format
Output uses the following format:

```
STATUS: OK
WORKLOAD: DOT
MODE: STD_THREAD
SIZE: 10000000
WORKERS: 4
SCHEDULE: STATIC
RESULT: value
CHECKSUM: value
AVG_TIME_MS: value
BEST_TIME_MS: value
WORST_TIME_MS: value
REPETITIONS: r
VALID: YES
```
## Scheduling Options
There are 3 scheduling options for parallel models, described as follows.
### Static Scheduling
Static scheduling gives each worker one contiguous block of approximately SIZE/workers indices. If the split isn't even, the first SIZE % workers workers have 1 extra index. This has the lowest overhead, but workloads can quickly become uneven and cause longer runtimes.
### Cyclic Scheduling
This schedule breaks the workloads into chunks of size CHUNK. Each worker is assigned a chunk and when all threads complete, they are assigned a new chunk. This involves a little more overhead than Static Scheduling, but improves runtime consistently across all models.
### Dynamic Scheduling
Dynamic Scheduling assigns chunks like in cyclic scheduling, but when one thread finishes processing its chunk, it is assigned a new chunk. This maximizes runtime because slower chunks do not cause processing to halt for other threads. However, this mode requires the most overhead to implement.
## Trace Mode
For each parallel model, the program supports a trace mode. The trace mode is enabled by setting MODE TRACE in the input. Trace mode outputs logs for when threads are created, when they are started, when they complete chunks, and when they are joined to the main thread or rank 0.
## Race Condition Demonstration
The program contains a controlled race condition demonstration. src/race.cpp contains a separate program to run a controlled race condition on the PI workload using the std_thread model. The race condition works as follows:

1. Each thread is assigned a point in the data and determines whether it is inside the circle or not.
2. Each thread reads the shared count variable and waits until each thread reaches this point.
    - At this point, each thread has read the same value of count.
3. After each thread reaches this point, each thread increments its local value of count, then writes it to the shared count variable and waits for each thread to complete writing.
    - Because each thread performs this write at the same time, only one increment is actually recorded in the shared variable. This causes the workload to lose increments and return an incorrect value, demonstrating a race condition.

## Source files for submission

| File                 | Purpose                                                                  |
|----------------------|--------------------------------------------------------------------------|
| `src/common.h`       | `Config` and `Data` types, plus the declarations of every model's functions    |
| `src/main.cpp`       | Reads and checks the config, makes the data, runs the model, and prints the report |
| `src/sequential.cpp` | `fillArray`, `dot_product`, and `monte_carlo`, the source of truth       |
| `src/mpi.cpp`       | MPI work assignment and collective reductions for all three workloads |
| `src/openmp.cpp`     | The same three functions with OpenMP, using `schedule(runtime)`          |
| `src/threads.cpp`    | The three workloads using `std::thread`                         |
| `src/thread_scheduler.h` | Thread scheduling, joining, and partial-result reduction |
| `src/timing.cpp`     | Calculates average, best, and worst elapsed times |
| `src/validation.cpp` | Compares workload results against the sequential reference |
| `src/race.cpp`      | Standalone race condition demo, built by `make docker-race` |
| `README.md`         | Hello there!