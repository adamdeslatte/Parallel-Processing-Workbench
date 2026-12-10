//authors: josh fulton, adam deslatte, mason baxter, carter lewis

#include <omp.h>
#include <mpi.h>

#include <climits>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#include <chrono>
#include <stdexcept>

#include "common.h"

const string SUPPORTED_MODES = "SEQUENTIAL STD_THREAD OPENMP MPI TRACE";
bool tracing = false;

// What gets reported for a run.
struct Result
{
    double value;
    long long checksum;
};

/*
description: helper function to allow strings to be broadcasted
return: none
precondition: MPI is initialized
postcondition: string is broadcasted to all other ranks other than root
*/
void broadcast_string(string &str, int rank)
{
    int length = 0;

    if (rank == 0)
        length = str.length();

    MPI_Bcast(&length, 1, MPI_INT, 0, MPI_COMM_WORLD);
    if (rank != 0)
        str.resize(length);
    if (length > 0)
        MPI_Bcast(&str[0], length, MPI_CHAR, 0, MPI_COMM_WORLD);
}

void broadcast_config(Config &cfg, int rank)
{
    long long size = cfg.size;
    int threads = cfg.threads;
    int processes = cfg.processes;
    long long chunk = cfg.chunk;
    unsigned long long seed = cfg.seed;
    int repetitions = cfg.repetitions;

    broadcast_string(cfg.workload, rank);
    broadcast_string(cfg.schedule, rank);
    broadcast_string(cfg.mode, rank);
    broadcast_string(cfg.model, rank);
    MPI_Bcast(&size, 1, MPI_LONG_LONG, 0, MPI_COMM_WORLD);
    MPI_Bcast(&threads, 1, MPI_INT, 0, MPI_COMM_WORLD);
    MPI_Bcast(&processes, 1, MPI_INT, 0, MPI_COMM_WORLD);
    MPI_Bcast(&chunk, 1, MPI_LONG_LONG, 0, MPI_COMM_WORLD);
    MPI_Bcast(&seed, 1, MPI_UNSIGNED_LONG_LONG, 0, MPI_COMM_WORLD);
    MPI_Bcast(&repetitions, 1, MPI_INT, 0, MPI_COMM_WORLD);

    if (rank != 0)
    {
        cfg.size = size;
        cfg.threads = threads;
        cfg.processes = processes;
        cfg.chunk = chunk;
        cfg.seed = seed;
        cfg.repetitions = repetitions;
    }
}

// ---------------------------------------------------------------------------
// Input parsing
// ---------------------------------------------------------------------------

string read_config()
{
    string text, line;
    while (getline(cin, line))
        text += line + "\n";
    return text;
}

// Whether word is one of the space-separated words in choices.
bool is_one_of(const string &word, const string &choices)
{
    return (" " + choices + " ").find(" " + word + " ") != string::npos;
}

// Reads a whole number no larger than max, which is the largest value its
// type can hold. Only digits are allowed, so signs, decimals, and trailing
// text are all rejected.
bool parse_number(const string &text, unsigned long long max, unsigned long long &out)
{
    if (text.empty())
        return false;
    out = 0;
    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] < '0' || text[i] > '9')
            return false;
        unsigned long long digit = text[i] - '0';
        if (out > (max - digit) / 10)
            return false; // would go over max
        out = out * 10 + digit;
    }
    return true;
}

// Fills cfg from the config text. Returns OK, INVALID_INPUT, or
// UNSUPPORTED_MODE.
string parse_config(const string &text, Config &cfg)
{
    map<string, string> fields;
    istringstream lines(text);
    string line;
    while (getline(lines, line))
    {
        if (!line.empty() && line[line.size() - 1] == '\r')
            line.erase(line.size() - 1);
        istringstream words(line);
        string key, value, extra;
        if (!(words >> key))
            continue; // blank line
        if (!(words >> value) || (words >> extra))
            return "INVALID_INPUT";
        if (fields.count(key))
            return "INVALID_INPUT"; // repeated key
        fields[key] = value;
    }

    string required = "WORKLOAD MODE SIZE THREADS PROCESSES SCHEDULE CHUNK SEED REPETITIONS";
    istringstream keys(required);
    string key;
    while (keys >> key)
    {

        if (!fields.count(key))
            return "INVALID_INPUT";
    }
    for (const auto &field : fields)
    {
        if (!is_one_of(field.first, required + " MODEL"))
            return "INVALID_INPUT";
    }

    cfg.workload = fields["WORKLOAD"];
    cfg.mode = fields["MODE"];
    cfg.schedule = fields["SCHEDULE"];
    unsigned long long size, threads, processes, chunk, repetitions;
    bool valid = is_one_of(cfg.workload, "LOOP DOT PI") &&
                 is_one_of(cfg.schedule, "STATIC CYCLIC DYNAMIC") &&
                 parse_number(fields["SIZE"], LLONG_MAX, size) && size >= 1 &&
                 parse_number(fields["THREADS"], INT_MAX, threads) && threads >= 1 &&
                 parse_number(fields["PROCESSES"], INT_MAX, processes) && processes >= 1 &&
                 parse_number(fields["CHUNK"], LLONG_MAX, chunk) && chunk >= 1 &&
                 parse_number(fields["SEED"], ULLONG_MAX, cfg.seed) &&
                 parse_number(fields["REPETITIONS"], INT_MAX, repetitions) && repetitions >= 1;
    if (!valid)
        return "INVALID_INPUT";
    cfg.size = size;
    cfg.threads = threads;
    cfg.processes = processes;
    cfg.chunk = chunk;
    cfg.repetitions = repetitions;
    // A well-formed config asking for a mode this program doesn't have.
    if (!is_one_of(cfg.mode, "SEQUENTIAL STD_THREAD OPENMP MPI COMPARE TRACE"))
    {
        return "UNSUPPORTED_MODE";
    }

    // MODEL is required for TRACE and not allowed otherwise.
    bool has_model = fields.count("MODEL") > 0;
    if (has_model != (cfg.mode == "TRACE"))
        return "INVALID_INPUT";
    if (has_model)
    {
        cfg.model = fields["MODEL"];
        if (!is_one_of(cfg.model, "STD_THREAD OPENMP MPI"))
            return "INVALID_INPUT";
    }

    // The checks below apply to the model that will run, which TRACE picks.
    const string model = has_model ? cfg.model : cfg.mode;

    // MPI uses int indices and int counts in its collective calls.
    if (model == "MPI" && cfg.size > INT_MAX)
    {
        return "INVALID_INPUT";
    }

    // OpenMP's runtime schedule accepts an int chunk size.
    if (model == "OPENMP" && cfg.schedule != "STATIC" &&
        min(cfg.chunk, cfg.size) > INT_MAX)
    {
        return "INVALID_INPUT";
    }

    if (!is_one_of(cfg.mode, SUPPORTED_MODES))
        return "UNSUPPORTED_MODE";
    return "OK";
}

// ---------------------------------------------------------------------------
// Data and running the models
// ---------------------------------------------------------------------------

// Fills the arrays the workload needs from SEED.
Data make_data(const Config &cfg)
{
    Data data;
    mt19937_64 gen(cfg.seed);
    if (cfg.workload == "LOOP")
    {
        data.loop.resize(cfg.size);
    }
    else if (cfg.workload == "DOT")
    {
        uniform_real_distribution<double> dis(-1.0, 1.0);
        data.a.resize(cfg.size);
        data.b.resize(cfg.size);
        for (long long i = 0; i < cfg.size; i++)
        {
            data.a[i] = dis(gen);
            data.b[i] = dis(gen);
        }
    }
    else
    {
        uniform_real_distribution<double> dis(0.0, 1.0);
        data.x.resize(cfg.size);
        data.y.resize(cfg.size);
        for (long long i = 0; i < cfg.size; i++)
        {
            data.x[i] = dis(gen);
            data.y[i] = dis(gen);
        }
    }
    return data;
}

// Gives the schedule(runtime) loops in openmp.cpp their thread count and
// schedule. CYCLIC is static scheduling with a chunk size, which deals chunks
// out in turn. A chunk size of 0 means even blocks.
void setup_openmp(const Config &cfg)
{
    omp_set_dynamic(0);
    omp_set_num_threads(cfg.threads);

    if (cfg.schedule == "STATIC")
    {
        omp_set_schedule(omp_sched_static, 0);
        return;
    }

    // A chunk larger than the input still represents one chunk.
    // parse_config checked that this effective size fits in int.
    const int chunk = static_cast<int>(min(cfg.chunk, cfg.size));

    if (cfg.schedule == "CYCLIC")
    {
        omp_set_schedule(omp_sched_static, chunk);
    }
    else
    {
        omp_set_schedule(omp_sched_dynamic, chunk);
    }
}

// Runs one model once. Returns the dot product for DOT and the number of
// points inside the circle for PI. LOOP's answer is the filled array.
double run_model(const string &model, const Config &cfg, Data &data)
{
    if (model == "OPENMP")
        setup_openmp(cfg);

    if (cfg.workload == "LOOP")
    {
        if (model == "OPENMP")
        {
            fillArray_openmp(data.loop);
        }
        else if (model == "STD_THREAD")
        {
            fillArray_threads(data.loop, cfg);
        }
        else if (model == "MPI")
        {
            fillArray_mpi(data.loop, cfg);
        }
        else
        {
            fillArray(data.loop);
        }
        return 0;
    }
    if (cfg.workload == "DOT")
    {
        if (model == "OPENMP")
            return dot_product_openmp(data.a, data.b);
        if (model == "MPI")
        {
            return dot_product_mpi(data.a, data.b, cfg);
        }
        if (model == "STD_THREAD")
            return dot_product_threads(data.a, data.b, cfg);
        return dot_product(data.a, data.b);
    }
    else
    {
        if (model == "OPENMP")
            return monte_carlo_openmp(data.x, data.y);
        if (model == "MPI")
        {
            return monte_carlo_mpi(data.x, data.y, cfg);
        }
        if (model == "STD_THREAD")
            return monte_carlo_threads(data.x, data.y, cfg);
        return monte_carlo(data.x, data.y);
    }
}

// ---------------------------------------------------------------------------
// Results
// ---------------------------------------------------------------------------

// Turns a model's answer into the RESULT and CHECKSUM to report.
Result summarize(const Config &cfg, const Data &data, double answer)
{
    Result result = {0, 0};
    if (cfg.workload == "LOOP")
    {
        // Weighting each value by its index catches values written to the wrong
        // place.
        for (long long i = 0; i < cfg.size; i++)
        {
            result.value += data.loop[i];
            // Weighted checksum modulo 2^63, computed using unsigned arithmetic.
            const unsigned long long term =
                static_cast<unsigned long long>(data.loop[i]) *
                static_cast<unsigned long long>(i + 1);

            const unsigned long long total =
                static_cast<unsigned long long>(result.checksum) + term;

            result.checksum = static_cast<long long>(
                total & static_cast<unsigned long long>(LLONG_MAX));
        }
    }
    else if (cfg.workload == "DOT")
    {
        result.value = answer;
        result.checksum = llround(answer * 1000000);
    }
    else
    {
        result.value = 4.0 * answer / cfg.size;
        result.checksum = answer;
    }
    return result;
}

void print_report(
    const Config &cfg,
    Result result,
    const TimingStats &timing,
    int workers,
    bool valid)
{
    printf("STATUS: OK\n");
    printf("WORKLOAD: %s\n", cfg.workload.c_str());
    printf("MODE: %s\n", cfg.mode.c_str());
    printf("SIZE: %lld\n", cfg.size);
    printf("WORKERS: %d\n", workers);
    printf("SCHEDULE: %s\n", cfg.schedule.c_str());
    printf("RESULT: %.12g\n", result.value);
    printf("CHECKSUM: %lld\n", result.checksum);
    printf("AVG_TIME_MS: %.9f\n", timing.average);
    printf("BEST_TIME_MS: %.9f\n", timing.best);
    printf("WORST_TIME_MS: %.9f\n", timing.worst);
    printf("REPETITIONS: %d\n", cfg.repetitions);
    printf("VALID: %s\n", valid ? "YES" : "NO");
}

int main(int argc, char **argv)
{
    int provided = 0;
    MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);

    int rank = 0;
    int processCount = 1;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &processCount);

    try
    {
        // Every rank must agree if this execution is supported
        int minimumSupport = 0;
        MPI_Allreduce(&provided, &minimumSupport, 1, MPI_INT,
                      MPI_MIN, MPI_COMM_WORLD);

        Config cfg{};
        string status;
        if (rank == 0)
        {
            status = parse_config(read_config(), cfg);
            if (status == "OK" && minimumSupport < MPI_THREAD_FUNNELED)
            {
                status = "UNSUPPORTED_MODE";
            }
            const string model = cfg.mode == "TRACE" ? cfg.model : cfg.mode;
            if (status == "OK")
            {
                if (model == "MPI")
                {
                    if (cfg.processes != processCount ||
                        (cfg.schedule == "DYNAMIC" && processCount < 2))
                    {
                        status = "INVALID_INPUT";
                    }
                }
                else if (processCount != 1)
                {
                    status = "UNSUPPORTED_MODE";
                }
            }
        }

        broadcast_string(status, rank);
        if (status != "OK")
        {
            if (rank == 0)
                printf("STATUS: %s\n", status.c_str());
            MPI_Finalize();
            return 0;
        }
        broadcast_config(cfg, rank);

        // TRACE runs MODEL with logging; every other mode is its own model.
        const string model = cfg.mode == "TRACE" ? cfg.model : cfg.mode;

        // Each rank generates the same inputs outside the timed intervals
        Data data = make_data(cfg);
        double expectedAnswer = 0.0;
        vector<int> expectedLoop;

        // Only rank 0 computes the sequential reference and validates results
        if (rank == 0)
        {
            expectedAnswer = run_model("SEQUENTIAL", cfg, data);
            if (cfg.workload == "LOOP")
                expectedLoop = data.loop;
        }
        if (cfg.workload == "LOOP")
        {
            fill(data.loop.begin(), data.loop.end(), -1);
        }

        // All MPI ranks participate in the unmeasured warmup. TRACE logs only
        // this run, so the timed trials don't include printing.
        tracing = cfg.mode == "TRACE";
        if (tracing)
        {
            setvbuf(stdout, nullptr, _IOLBF, 0);
            if (model == "MPI")
                printf("TRACE: START rank %d of %d\n", rank, processCount);
        }
        const double warmupAnswer = run_model(model, cfg, data);
        if (tracing)
        {
            if (model == "MPI")
                printf("TRACE: COMPLETE rank %d (MPI_Allreduce done)\n", rank);
            if (rank == 0)
                printf("TRACE: REDUCE final value %.12g\n", warmupAnswer);
        }
        tracing = false;
        bool valid = true;
        if (rank == 0)
        {
            valid = validate_result(
                cfg, expectedLoop, expectedAnswer, data, warmupAnswer);
        }

        int workers = 1;
        if (model == "STD_THREAD")
        {
            workers = cfg.threads;
        }
        else if (model == "OPENMP")
        {
            workers = openmp_workers;
        }
        else if (model == "MPI")
        {
            workers = processCount;
            if (cfg.schedule == "DYNAMIC")
                --workers;
        }

        vector<double> times;
        if (rank == 0)
            times.reserve(cfg.repetitions);
        Result result = {0, 0};

        for (int trial = 0; trial < cfg.repetitions; ++trial)
        {
            // Reset outside timing so earlier runs cannot hide missing writes.
            if (cfg.workload == "LOOP")
            {
                fill(data.loop.begin(), data.loop.end(), -1);
            }
            if (model == "MPI")
                MPI_Barrier(MPI_COMM_WORLD);

            const auto start = chrono::steady_clock::now();
            const double answer = run_model(model, cfg, data);

            // Include the final result/checksum calculation on rank 0.
            if (rank == 0)
                result = summarize(cfg, data, answer);
            const auto stop = chrono::steady_clock::now();
            const double elapsedMs =
                chrono::duration<double, milli>(stop - start).count();

            double trialMs = elapsedMs;
            if (model == "MPI")
            {
                // Workload communication is timed. Collecting timing statistics
                // is outside the interval. Report the slowest rank each trial.
                MPI_Reduce(&elapsedMs, &trialMs, 1, MPI_DOUBLE,
                           MPI_MAX, 0, MPI_COMM_WORLD);
            }

            if (rank == 0)
            {
                times.push_back(trialMs);
                const bool trialValid = validate_result(
                    cfg, expectedLoop, expectedAnswer, data, answer);
                valid = valid && trialValid;
            }

            if (model == "OPENMP" && openmp_workers != workers)
            {
                throw runtime_error("OpenMP team size changed between trials.");
            }
        }

        if (rank == 0)
        {
            const TimingStats timing = summarize_times(times);
            print_report(cfg, result, timing, workers, valid);
            for (size_t trial = 0; trial < times.size(); ++trial)
            {
                printf("TRIAL_TIME_MS: %zu %.9f\n", trial + 1, times[trial]);
            }
        }

        // All ranks finish with the same validation status.
        int exitCode = valid ? 0 : 1;
        MPI_Bcast(&exitCode, 1, MPI_INT, 0, MPI_COMM_WORLD);
        MPI_Finalize();
        return exitCode;
    }
    catch (const exception &error)
    {
        cerr << "Rank " << rank << " failed: " << error.what() << "\n";
        // A peer may already be waiting
        MPI_Abort(MPI_COMM_WORLD, 1);
        return 1;
    }
}
