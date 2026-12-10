//authors: josh fulton, adam deslatte, mason baxter, carter lewis

#ifndef COMMON_H
#define COMMON_H

#include <string>
#include <vector>
using namespace std;

// The settings read from the input config.
struct Config {
    string workload;  // LOOP, DOT, or PI
    string mode;      // SEQUENTIAL, STD_THREAD, OPENMP, MPI, COMPARE, or TRACE
    string model;     // only given with MODE TRACE
    long long size;
    int threads;
    int processes;
    string schedule;  // STATIC, CYCLIC, or DYNAMIC
    long long chunk;
    unsigned long long seed;
    int repetitions;


};

extern bool tracing;

// The arrays the workloads use, filled from SEED before any timing starts.
// LOOP writes loop, DOT reads a and b, and PI reads the points x and y.
struct Data {
    vector<int> loop;
    vector<double> a, b;
    vector<double> x, y;
};

struct TimeStats {
    double avg_time;
    double best_time;
    double worst_ms;
    double speedup;
    double efficiency;
};


const int M = 3;

// sequential.cpp
void fillArray(vector<int>& data);
double dot_product(const vector<double>& v1, const vector<double>& v2);
long long monte_carlo(const vector<double>& x, const vector<double>& y);

// openmp.cpp. main sets the thread count and schedule before calling these.
void fillArray_openmp(vector<int>& data);
double dot_product_openmp(const vector<double>& v1, const vector<double>& v2);
long long monte_carlo_openmp(const vector<double>& x, const vector<double>& y);

// mpi.cpp
void fillArray_mpi(vector<int>& data, const Config& cfg);
double dot_product_mpi(const vector<double>& v1, const vector<double>& v2, const Config& cfg);
long long monte_carlo_mpi(const vector<double>& x, const vector<double>& y, const Config& cfg);

// threads.cpp. Each splits the work among cfg.threads threads using
// cfg.schedule and cfg.chunk.
void fillArray_threads(vector<int>& data, const Config& cfg);
double dot_product_threads(const vector<double>& v1, const vector<double>& v2, const Config& cfg);
long long monte_carlo_threads(const vector<double>& x, const vector<double>& y, const Config& cfg);

// Actual team size recorded inside the OpenMP workload.
extern int openmp_workers;

struct TimingStats {
    double average;
    double best;
    double worst;
};

TimingStats summarize_times(const vector<double>& times);

// validation.cpp
bool validate_result(
    const Config& cfg,
    const vector<int>& expectedLoop,
    double expectedAnswer,
    const Data& data,
    double actualAnswer
);

TimeStats execution_time(const Config& cfg, Data& data, vector<double>& x, vector<double>& y);


#endif
