//authors: josh fulton, adam deslatte, mason baxter, carter lewis

#include <cerrno>
#include <climits>
#include <condition_variable>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <random>
#include <atomic>
#include <string>
#include <thread>

#include "../src/common.h"

class Barrier {
    public:
        explicit Barrier(int count): count_(count) {}

        void wait() {
            unique_lock<mutex> lock(mutex_);
            const long long generation = generation_;

            if (++waiting_ == count_) {
                waiting_ = 0;
                ++generation_;
                changed_.notify_all();
            } else {
                changed_.wait(lock, [&] {return generation != generation_; });
            }
        }

    private:
        mutex mutex_;
        condition_variable changed_;
        const int count_;
        int waiting_ = 0;
        long long generation_ = 0;
};

static bool isInside(const vector<double>& x, const vector<double>& y, long long i) {
    return x[i] * x[i] + y[i] * y[i] <= 1.0;
}

static void makePoints(long long size, unsigned long long seed,
        vector<double>& x, vector<double>& y) {
    mt19937_64 gen(seed);
    uniform_real_distribution<double> dis(0.0,1.0);
    x.resize(size);
    y.resize(size);
    for (long long i = 0; i < size; i++) {
        x[i] = dis(gen);
        y[i] = dis(gen);
    }
}

static long long predictRacy(const vector<double>& x, const vector<double>& y,
        int threads) {
    const long long size = static_cast<long long>(x.size());
    const long long rounds = (size + threads - 1) / threads;
    long long count = 0;

    for (long long r = 0; r < rounds; r++) {
        bool anyHit = false;
        for (int t = 0; t < threads; t++) {
            const long long i = r * threads + t;
            if (i < size && isInside(x, y, i)) {
                anyHit = true;
            }
        }
        if (anyHit) {
            count++;
        }
    }
    return count;
}

static bool parseNumber (const char* text, unsigned long long low,
        unsigned long long high, unsigned long long& value) {
    if (*text == '\0') {
        return false;
    }
    for (const char* c = text; *c != '\0'; c++) {
        if (*c < '0' || *c > '9') {
            return false;
        }
    }
    errno = 0;
    value = strtoull(text, nullptr, 10);
    return errno == 0 && value >= low && value <= high;
}

static long long countThreads (const vector<double>& x, const vector<double>& y,
        int threads, bool racy) {
    const long long size = static_cast<long long>(x.size());
    const long long rounds = (size + threads - 1) / threads;
    atomic<long long> inside{0};
    Barrier barrier(threads);
    vector<thread> workers;

    for (int t = 0; t < threads; t++) {
        workers.emplace_back([&, t] {
            for (long long r = 0; r < rounds; r++) {
                const long long i = r * threads + t;
                const bool hit = i < size && isInside(x, y, i);

                const long long seen = inside.load();
                barrier.wait();

                if (hit) {
                    if (racy) {
                        inside.store(seen + 1);
                    } else {
                        inside.fetch_add(1);
                    }
                }
                barrier.wait();
            }
        });
    }

    for (thread& worker: workers) {
        worker.join();
    }
    return inside.load();
}

static void printResult (const string& label, long long inside, long long expected) {
    cout << left << setw(20) << label << " INSIDE: " << inside
        << "  LOST: " << expected - inside << "\n";
}


int main (int argc, char* argv[]) {
    unsigned long long size = 100000;
    unsigned long long threads = 4;
    unsigned long long seed = 42;

    if (argc > 4 ||
            (argc > 1 && !parseNumber(argv[1], 1, LLONG_MAX, size)) ||
            (argc > 2 && !parseNumber(argv[2], 2, 1024, threads)) ||
            (argc > 3 && !parseNumber(argv[3], 0, ULLONG_MAX, seed))) {
        cerr << "usage: " << argv[0] << " [SIZE >= 1 [THREADS 2..1024 [SEED]]]\n";
        return 1;
    }

    vector<double> x, y;
    makePoints(static_cast<long long>(size), seed, x, y);

    const long long expected = monte_carlo(x, y);
    const long long predicted = predictRacy(x, y, static_cast<int>(threads));

    cout << "RACE DEMO WORKLOAD: PI   SIZE: " << size
        << "  THREADS: " << threads << "  SEED: " << seed << "\n";
    cout << left << setw(20) << "SEQUENTIAL" << " INSIDE: " << expected << "\n";
    cout << left << setw(20) << "PREDICTED RACY" << " INSIDE: " << predicted << "\n";

    const int count = static_cast<int>(threads);
    printResult("STD_THREAD RACY", countThreads(x, y, count, true), expected);
    printResult("STD_THREAD FIXED", countThreads(x, y, count, false), expected);

    return 0;
}
