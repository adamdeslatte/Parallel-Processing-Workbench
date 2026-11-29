#include <omp.h>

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

// The modes this version runs. MPI, COMPARE, and TRACE report
// UNSUPPORTED_MODE.
const string SUPPORTED_MODES = "SEQUENTIAL STD_THREAD OPENMP";

// What gets reported for a run.
struct Result {
  double value;
  long long checksum;
};

// ---------------------------------------------------------------------------
// Input parsing
// ---------------------------------------------------------------------------

string read_config() {
  string text, line;
  while (getline(cin, line)) text += line + "\n";
  return text;
}

// Whether word is one of the space-separated words in choices.
bool is_one_of(const string& word, const string& choices) {
  return (" " + choices + " ").find(" " + word + " ") != string::npos;
}

// Reads a whole number no larger than max, which is the largest value its
// type can hold. Only digits are allowed, so signs, decimals, and trailing
// text are all rejected.
bool parse_number(const string& text, unsigned long long max, unsigned long long& out) {
  if (text.empty()) return false;
  out = 0;
  for (size_t i = 0; i < text.size(); i++) {
    if (text[i] < '0' || text[i] > '9') return false;
    unsigned long long digit = text[i] - '0';
    if (out > (max - digit) / 10) return false;  // would go over max
    out = out * 10 + digit;
  }
  return true;
}

// Fills cfg from the config text. Returns OK, INVALID_INPUT, or
// UNSUPPORTED_MODE.
string parse_config(const string& text, Config& cfg) {
  map<string, string> fields;
  istringstream lines(text);
  string line;
  while (getline(lines, line)) {
    if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
    istringstream words(line);
    string key, value, extra;
    if (!(words >> key)) continue;  // blank line
    if (!(words >> value) || (words >> extra)) return "INVALID_INPUT";
    if (fields.count(key)) return "INVALID_INPUT";  // repeated key
    fields[key] = value;
  }

  string required = "WORKLOAD MODE SIZE THREADS PROCESSES SCHEDULE CHUNK SEED REPETITIONS";
  istringstream keys(required);
  string key;
  while (keys >> key) {
    if (!fields.count(key)) return "INVALID_INPUT";
  }
  for (const auto& field : fields) {
    if (!is_one_of(field.first, required + " MODEL")) return "INVALID_INPUT";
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
  if (!valid) return "INVALID_INPUT";
  cfg.size = size;
  cfg.threads = threads;
  cfg.processes = processes;
  cfg.chunk = chunk;
  cfg.repetitions = repetitions;

  // A well-formed config asking for a mode this program doesn't have.
  if (!is_one_of(cfg.mode, "SEQUENTIAL STD_THREAD OPENMP MPI COMPARE TRACE")) {
    return "UNSUPPORTED_MODE";
  }

  // MODEL is required for TRACE and not allowed otherwise.
  bool has_model = fields.count("MODEL") > 0;
  if (has_model != (cfg.mode == "TRACE")) return "INVALID_INPUT";
  if (has_model) {
    cfg.model = fields["MODEL"];
    if (!is_one_of(cfg.model, "STD_THREAD OPENMP MPI")) return "INVALID_INPUT";
  }

  if (!is_one_of(cfg.mode, SUPPORTED_MODES)) return "UNSUPPORTED_MODE";
  return "OK";
}

// ---------------------------------------------------------------------------
// Data and running the models
// ---------------------------------------------------------------------------

// Fills the arrays the workload needs from SEED.
Data make_data(const Config& cfg) {
  Data data;
  mt19937_64 gen(cfg.seed);
  if (cfg.workload == "LOOP") {
    data.loop.resize(cfg.size);
  } else if (cfg.workload == "DOT") {
    uniform_real_distribution<double> dis(-1.0, 1.0);
    data.a.resize(cfg.size);
    data.b.resize(cfg.size);
    for (long long i = 0; i < cfg.size; i++) {
      data.a[i] = dis(gen);
      data.b[i] = dis(gen);
    }
  } else {
    uniform_real_distribution<double> dis(0.0, 1.0);
    data.x.resize(cfg.size);
    data.y.resize(cfg.size);
    for (long long i = 0; i < cfg.size; i++) {
      data.x[i] = dis(gen);
      data.y[i] = dis(gen);
    }
  }
  return data;
}

// Gives the schedule(runtime) loops in openmp.cpp their thread count and
// schedule. CYCLIC is static scheduling with a chunk size, which deals chunks
// out in turn. A chunk size of 0 means even blocks.
void setup_openmp(const Config& cfg) {
  omp_set_dynamic(0);
  omp_set_num_threads(cfg.threads);
  if (cfg.schedule == "STATIC") {
    omp_set_schedule(omp_sched_static, 0);
  } else if (cfg.schedule == "CYCLIC") {
    omp_set_schedule(omp_sched_static, cfg.chunk);
  } else {
    omp_set_schedule(omp_sched_dynamic, cfg.chunk);
  }
}

// Runs one model once. Returns the dot product for DOT and the number of
// points inside the circle for PI. LOOP's answer is the filled array.
double run_model(const string& model, const Config& cfg, Data& data) {
  if (model == "OPENMP") setup_openmp(cfg);

  if (cfg.workload == "LOOP") {
    if (model == "OPENMP") {
      fillArray_openmp(data.loop);
    } else if (model == "STD_THREAD") {
      fillArray_threads(data.loop, cfg);
    } else {
      fillArray(data.loop);
    }
    return 0;
  } else if (cfg.workload == "DOT") {
    if (model == "OPENMP") return dot_product_openmp(data.a, data.b);
    if (model == "STD_THREAD") return dot_product_threads(data.a, data.b, cfg);
    return dot_product(data.a, data.b);
  } else {
    if (model == "OPENMP") return monte_carlo_openmp(data.x, data.y);
    if (model == "STD_THREAD") return monte_carlo_threads(data.x, data.y, cfg);
    return monte_carlo(data.x, data.y);
  }
}

// ---------------------------------------------------------------------------
// Results
// ---------------------------------------------------------------------------

// Turns a model's answer into the RESULT and CHECKSUM to report.
Result summarize(const Config& cfg, const Data& data, double answer) {
  Result result = {0, 0};
  if (cfg.workload == "LOOP") {
    // Weighting each value by its index catches values written to the wrong
    // place.
    for (long long i = 0; i < cfg.size; i++) {
      result.value += data.loop[i];
      result.checksum += data.loop[i] * (i + 1);
    }
  } else if (cfg.workload == "DOT") {
    result.value = answer;
    result.checksum = llround(answer * 1000000);
  } else {
    result.value = 4.0 * answer / cfg.size;
    result.checksum = answer;
  }
  return result;
}

void print_report(
    const Config& cfg,
    Result result,
    const TimingStats& timing,
    int workers,
    bool valid
) {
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

int main() {
  Config cfg;
  string status = parse_config(read_config(), cfg);
  if (status != "OK") {
    printf("STATUS: %s\n", status.c_str());
    return 0;
  }

  try {
        // Input generation is outside all measured intervals
        Data data = make_data(cfg);

        // Obtain the sequential reference using these exact inputs
        const double expectedAnswer =
            run_model("SEQUENTIAL", cfg, data);

        vector<int> expectedLoop;

        if (cfg.workload == "LOOP") {
            expectedLoop = data.loop;
            fill(data.loop.begin(), data.loop.end(), -1);
        }

        // One unmeasured warmup for the selected model
        const double warmupAnswer = run_model(cfg.mode, cfg, data);

        bool valid = validate_result(
            cfg, expectedLoop, expectedAnswer, data, warmupAnswer
        );

        int workers = 1;

        if (cfg.mode == "STD_THREAD") {
            workers = cfg.threads;
        } else if (cfg.mode == "OPENMP") {
            workers = openmp_workers;
        }

        vector<double> times;
        times.reserve(cfg.repetitions);

        Result result = {0, 0};

        for (int trial = 0; trial < cfg.repetitions; ++trial) {
            // Prevent a previous correct LOOP run from hiding missing writes
            // Resetting the output buffer is outside the measured interval
            if (cfg.workload == "LOOP") {
                fill(data.loop.begin(), data.loop.end(), -1);
            }

            const auto start = chrono::steady_clock::now();

            const double answer = run_model(cfg.mode, cfg, data);

            // Include result/checksum computation in the measured interval.
            result = summarize(cfg, data, answer);

            const auto stop = chrono::steady_clock::now();

            const double elapsedMs =
                chrono::duration<double, milli>(stop - start).count();

            times.push_back(elapsedMs);

            // Validation is outside the measured interval
            const bool trialValid = validate_result(
                cfg, expectedLoop, expectedAnswer, data, answer
            );

            valid = valid && trialValid;

            if (cfg.mode == "OPENMP" &&
                openmp_workers != workers) {
                throw runtime_error(
                    "OpenMP team size changed between trials."
                );
            }
        }

        const TimingStats timing = summarize_times(times);
        print_report(cfg, result, timing, workers, valid);

        // Retain each measurement for the empirical study
        // All printing occurs after the timing trials
        for (size_t trial = 0; trial < times.size(); ++trial) {
            printf(
                "TRIAL_TIME_MS: %zu %.9f\n",
                trial + 1,
                times[trial]
            );
        }

        return valid ? 0 : 1;
    } catch (const exception& error) {
        cerr << "Execution failed: " << error.what() << "\n";
        return 1;
    }
}