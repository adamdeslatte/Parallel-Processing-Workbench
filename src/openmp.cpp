#include <cstdint>
#include <stdexcept>

#include "common.h"
#include <omp.h>

// schedule(runtime) uses the thread count and schedule main set from the
// config.

int openmp_workers = 1;

void fillArray_openmp(vector<int>& data) {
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

  double sum = 0;
  const size_t n = v1.size();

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
