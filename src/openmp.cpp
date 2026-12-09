//authors: josh fulton, adam deslatte, mason baxter, carter lewis

#include <cstdint>
#include <stdexcept>
#include <cstdio>
#include <omp.h>

#include "common.h"
#include <omp.h>

// schedule(runtime) uses the thread count and schedule main set from the config
// T is int for LOOP, double for DOT, and long long for PI
template<typename T, typename Body>
// Body(i) returns worker i's contribution to the total result, or the work done at each step
static T traceLoop(long long n, Body body) {
    T total{};
#pragma omp parallel // run the following in parallel; each thread runs all this code
    {
        int id = omp_get_thread_num();
        if (id == 0) openmp_workers = omp_get_num_threads();
        printf("TRACE: CREATE thread %d\n", id);
        printf("TRACE: START thread %d\n", id);
        T local{};
        long long first = -1, last = -2;
// Each thread gets some iterations of the for loop
#pragma omp for schedule(runtime) nowait
        for (long long i = 0; i < n; i++) {
            if (i != last + 1) {
                if (first >= 0) printf("TRACE: ASSIGN thread %d range [%lld, %lld]\n", id, first, last);
                first = i;
            }
            last = i;
            local += body(i);
        }

        if (first >= 0) printf("TRACE: ASSIGN thread %d range [%lld, %lld]\n", id, first, last);
        printf("TRACE: PARTIAL thread %d value %.12g\n", id, (double)local);
// Only one thread at a time can run the next statement; kinda like a mutex
#pragma omp critical
        total += local;
    }

    // every thread must finish before total is returned
    for (int t = 0; t < omp_get_max_threads(); t++) printf("TRACE: JOIN thread %d\n", t);
    return total;
}

int openmp_workers = 1;

void fillArray_openmp(vector<int>& data) {
    if (tracing) {
        // [&] - lambda captures data by reference
        traceLoop<int>(data.size(), [&](long long i) {
            uint64_t r = i % M;
            data[i] = (r * r % M + 3 * r % M + 7) % M;
            return 0;
        });
        return;
    }

#pragma omp parallel for schedule(runtime)
    for (size_t i = 0; i < data.size(); i++) {
        if (i == 0) {
            openmp_workers = omp_get_num_threads();
        }
        uint64_t r = i % M;
        data[i] = (r * r % M + 3 * r % M + 7) % M;
    }
}

double dot_product_openmp(const vector<double>& v1, const vector<double>& v2) {
    if (v1.size() != v2.size()) {
        throw std::runtime_error("Vectors must be equal size to take dot product.");
    }

    // [&] - lambda captures v1 and v2 by reference
    if (tracing) return traceLoop<double>(v1.size(), [&](long long i) {return v1[i] * v2[i]; });

    double sum = 0;
    const size_t n = v1.size();

// reduction(+:sum) prevents race condition by giving each thread its own sum,
// then merging safely at the end
#pragma omp parallel for reduction(+:sum) schedule(runtime)
    for (size_t i = 0; i < n; i++) {
        if (i == 0) {
            openmp_workers = omp_get_num_threads();
        }
        sum += v1[i] * v2[i];
    }
    return sum;
}

long long monte_carlo_openmp(const vector<double>& x, const vector<double>& y) {
    long long inside = 0;
    // [&] - Lambda captures x and y by reference
    if (tracing) return traceLoop<long long>(x.size(), [&](long long i) {
        return x[i] * x[i] + y[i] * y[i] <= 1.0 ? 1LL : 0LL;
    });

// Same here, each thread gets its own inside, then safely merged at the end
#pragma omp parallel for reduction(+:inside) schedule(runtime)
    for (size_t i = 0; i < x.size(); i++) {
        if (i == 0) {
            openmp_workers = omp_get_num_threads();
        }
        if (x[i] * x[i] + y[i] * y[i] <= 1.0) {
            inside++;
        }
    }
    return inside;
}
