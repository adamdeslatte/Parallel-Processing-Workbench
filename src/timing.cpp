//authors: josh fulton, adam deslatte, mason baxter, carter lewis
#include "common.h"

#include <algorithm>
#include <stdexcept>

//************************************************************
// description: Summarize elapsed times measured in milliseconds
// return: TimingStats
// precondition: times contains at least one measurement
// postcondition: Returns average, minimum, and maximum times
//************************************************************
TimingStats summarize_times(const vector<double>& times) {
    if (times.empty()) {
        throw invalid_argument("No timing measurements were supplied.");
    }

    TimingStats stats;
    stats.average = 0.0;
    stats.best = times[0];
    stats.worst = times[0];

    for (double time : times) {
        stats.average += time;
        stats.best = min(stats.best, time);
        stats.worst = max(stats.worst, time);
    }

    stats.average /= times.size();
    return stats;
}
