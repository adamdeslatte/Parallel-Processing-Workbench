//authors: josh fulton, adam deslatte, mason baxter, carter lewis
#include "common.h"

#include <algorithm>
#include <cmath>

//************************************************************
// description: Compares a workload result with its sequential result.
// return: bool
// precondition: Expected and actual computations use the same inputs.
//      cfg is valid. expectedLoop holds the sequential LOOP output.
// postcondition: Returns true when the results agree. DOT uses an
//      absolute-plus-relative tolerance. LOOP and PI use equality.
//************************************************************
bool validate_result(
    const Config& cfg,
    const vector<int>& expectedLoop,
    double expectedAnswer,
    const Data& data,
    double actualAnswer
) {
    if (cfg.workload == "LOOP") {
        return data.loop == expectedLoop;
    }

    if (!isfinite(expectedAnswer) || !isfinite(actualAnswer)) {
        return false;
    }

    if (cfg.workload == "DOT") {
        const double absoluteTolerance = 1e-9;
        const double relativeTolerance = 1e-9;

        const double difference = abs(actualAnswer - expectedAnswer);
        const double scale =
            max(abs(actualAnswer), abs(expectedAnswer));

        return difference <=
               absoluteTolerance + relativeTolerance * scale;
    }

    if (cfg.workload == "PI") {
        return data.x.size() == static_cast<size_t>(cfg.size) &&
               data.y.size() == static_cast<size_t>(cfg.size) &&
               actualAnswer >= 0 &&
               actualAnswer <= cfg.size &&
               actualAnswer == expectedAnswer;
    }

    return false;
}
