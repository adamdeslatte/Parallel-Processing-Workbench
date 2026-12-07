//authors: josh fulton, adam deslatte, mason baxter, carter lewis

#include <cstdint>
#include <stdexcept>

#include "common.h"

void fillArray(vector<int>& data) {
    for (size_t i = 0; i < data.size(); i++) {
        uint64_t r = i % M;
        data[i] = (r * r % M + 3 * r % M + 7) % M;
    }
}

double dot_product(const vector<double>& v1, const vector<double>& v2) {
    if (v1.size() != v2.size()) {
        throw std::runtime_error("Vectors must be equal size to take dot product.");
    }

    double sum = 0;

    for (size_t i = 0; i < v1.size() && i < v2.size(); i++) {
        sum += v1[i] * v2[i];
    }

    return sum;
}

// Counts how many of the points (x[i], y[i]) land inside the circle.
long long monte_carlo(const vector<double>& x, const vector<double>& y) {
    long long inside = 0;

    for (size_t i = 0; i < x.size(); i++) {
        if (x[i] * x[i] + y[i] * y[i] <= 1.0) {
            inside++;
        }
    }
    return inside;
}

