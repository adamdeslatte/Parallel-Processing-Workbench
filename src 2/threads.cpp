//authors: josh fulton, adam deslatte, mason baxter, carter lewis

#include "common.h"
#include "thread_scheduler.h"

#include <cstdint>
#include <stdexcept>

//************************************************************
// description: Fills array elements in the range [begin, end).
// return: int (always 0; no numeric reduction is needed).
// precondition: 0 <= begin <= end <= data.size(); M is positive.
//      No other worker writes to this range or resizes data.
// postcondition: The range contains the loop formula values.
//      Elements outside the range are unchanged.
//************************************************************
static int fillRange(
    long long begin,
    long long end,
    vector<int>& data
) {
    for (long long i = begin; i < end; ++i) {
        uint64_t r = i % M;
        data[i] = (r * r % M + 3 * r % M + 7) % M;
    }

    return 0;
}

//************************************************************
// description: Fills the array using the configured thread schedule.
// return: void
// precondition: cfg is validated; data.size() fits in long long.
//      No other code accesses data while workers write to it.
// postcondition: On success, all elements contain the loop formula
//      values and all worker threads have been joined.
//************************************************************
void fillArray_threads(vector<int>& data, const Config& cfg) {
    runThreads<int>(
        static_cast<long long>(data.size()),
        cfg,
        // [&data] lets this small function use the existing array.
        [&data](long long begin, long long end) {
            return fillRange(begin, end, data);
        }
    );
}

//************************************************************
// description: Computes a dot-product partial sum over [begin, end).
// return: double
// precondition: 0 <= begin <= end <= both vector sizes.
//      Neither input vector is modified during the computation.
// postcondition: Returns the sum of v1[i] * v2[i] for the range.
//      Both input vectors are unchanged.
//************************************************************
static double dotRange(
    long long begin,
    long long end,
    const vector<double>& v1,
    const vector<double>& v2
) {
    double sum = 0.0;

    for (long long i = begin; i < end; ++i) {
        sum += v1[i] * v2[i];
    }

    return sum;
}

//************************************************************
// description: Computes a dot product using per-thread partial sums.
// return: double
// precondition: cfg is validated; vector sizes fit in long long.
//      Neither input vector is modified during the computation.
// postcondition: On success, returns the combined dot product and
//      joins all workers. Throws runtime_error for unequal sizes.
//      Inputs are unchanged; floating-point rounding may vary
//      with the schedule and thread count.
//************************************************************
double dot_product_threads(
    const vector<double>& v1,
    const vector<double>& v2,
    const Config& cfg
) {
    if (v1.size() != v2.size()) {
        throw runtime_error(
            "Vectors must be equal size to take dot product."
        );
    }

    return runThreads<double>(
        static_cast<long long>(v1.size()),
        cfg,
        [&v1, &v2](long long begin, long long end) {
            return dotRange(begin, end, v1, v2);
        }
    );
}

//************************************************************
// description: Counts points inside or on the unit circle in a range.
// return: long long (number of points satisfying x*x + y*y <= 1).
// precondition: 0 <= begin <= end <= both vector sizes.
//      Coordinates are in [0, 1] and remain unchanged.
// postcondition: Returns the inside-circle count for [begin, end).
//      Both coordinate vectors are unchanged.
//************************************************************
static long long countInsideRange(
    long long begin,
    long long end,
    const vector<double>& x,
    const vector<double>& y
) {
    long long inside = 0;

    for (long long i = begin; i < end; ++i) {
        if (x[i] * x[i] + y[i] * y[i] <= 1.0) {
            ++inside;
        }
    }

    return inside;
}

//************************************************************
// description: Counts inside-circle points using the configured threads.
// return: long long (inside-circle count, not the estimate of pi).
// precondition: cfg is validated; vector sizes fit in long long.
//      Coordinates are in [0, 1] and remain unchanged.
// postcondition: On success, returns the combined count and joins
//      all workers. Throws runtime_error for unequal sizes.
//      Both coordinate vectors are unchanged.
//************************************************************
long long monte_carlo_threads(
    const vector<double>& x,
    const vector<double>& y,
    const Config& cfg
) {
    if (x.size() != y.size()) {
        throw runtime_error(
            "Coordinate vectors must be equal size."
        );
    }

    return runThreads<long long>(
        static_cast<long long>(x.size()),
        cfg,
        [&x, &y](long long begin, long long end) {
            return countInsideRange(begin, end, x, y);
        }
    );
}
