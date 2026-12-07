//authors: josh fulton, adam deslatte, mason baxter, carter lewis

#ifndef THREAD_SCHEDULER_H
#define THREAD_SCHEDULER_H

#include "common.h"

#include <algorithm>
#include <mutex>
#include <thread>
#include <vector>
#include <cstdio>

//************************************************************
// description: Distributes ranges among threads and adds their results.
// return: Result (the sum of all worker partial results).
// precondition: count >= 0 and cfg.threads > 0. cfg.schedule is
//      STATIC, CYCLIC, or DYNAMIC; cfg.chunk > 0 for CYCLIC
//      and DYNAMIC. work(begin, end) handles [begin, end),
//      supports concurrent calls, and does not throw. Result{}
//      represents zero, and result addition must not overflow.
// postcondition: On success, each index in [0, count) is processed
//      once, all workers are joined, and their results are summed.
//      If thread creation fails, existing workers are joined
//      before the exception is rethrown.
//************************************************************
template <typename Result, typename Function>
static Result runThreads(long long count, const Config& cfg, Function work) {
    vector<Result> partials(cfg.threads, Result{});
    vector<thread> threads;
    threads.reserve(cfg.threads);

    mutex nextMutex;
    long long next = 0;

    // [&] uses this function's variables by reference
    // id passed by value
    // All workers are joined before those referenced variables go away
    auto worker = [&](int id) {
        if (tracing) printf("TRACE: START thread %d\n", id);
        Result local{};

        // STATIC: one contiguous block per worker.
        if (cfg.schedule == "STATIC") {
            const long long blockSize = count / cfg.threads;
            const long long remainder = count % cfg.threads;

            const long long begin =
                id * blockSize + min<long long>(id, remainder);

            const long long end =
                begin + blockSize + (id < remainder ? 1 : 0);

            if (tracing) printf("TRACE: ASSIGN thread %d range [%lld, %lld]\n", id, begin, end - 1);
            local += work(begin, end);
        } else if (cfg.schedule == "CYCLIC") {
            // CYCLIC: deal fixed-size chunks to workers in turn.
            const long long chunkCount =
                count / cfg.chunk + (count % cfg.chunk != 0);

            long long chunkId = id;

            while (chunkId < chunkCount) {
                const long long begin = chunkId * cfg.chunk;
                const long long end =
                    begin + min(cfg.chunk, count - begin);

                if (tracing) printf("TRACE: ASSIGN thread %d range [%lld, %lld]\n", id, begin, end - 1);
                local += work(begin, end);

                if (chunkCount - chunkId <= cfg.threads) {
                    break;
                }

                chunkId += cfg.threads;
            }
        } else {
            // DYNAMIC: claim a chunk under the mutex, then compute unlocked.
            while (true) {
                long long begin;
                long long end;

                {
                    lock_guard<mutex> lock(nextMutex);

                    if (next == count) {
                        break;
                    }

                    begin = next;
                    end = begin + min(cfg.chunk, count - begin);
                    next = end;
                }

                if (tracing) printf("TRACE: ASSIGN thread %d range [%lld, %lld]\n", id, begin, end - 1);
                local += work(begin, end);
            }
        }

        // Publish once; the main thread reads this only after joining.
        if (tracing) printf("TRACE: PARTIAL thread %d value %.12g\n", id, (double)local);
        partials[id] = local;
    };

    try {
        for (int id = 0; id < cfg.threads; ++id) {
            if (tracing) printf("TRACE: CREATE thread %d\n", id);
            threads.emplace_back(worker, id);
        }
    } catch (...) {
        // Join workers already created if starting another worker fails.
        for (thread& workerThread: threads) {
            workerThread.join();
        }
        throw;
    }

    for (size_t i = 0; i < threads.size(); i++) {
        threads[i].join();
        if (tracing) printf("TRACE: JOIN thread %d\n", (int)i);
    }

    Result total{};
    for (const Result& partial : partials) {
        total += partial;
    }
    return total;
}

#endif
