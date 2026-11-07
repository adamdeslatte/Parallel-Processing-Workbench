#pragma once

#include <chrono>
#include <iostream>

// Reports how long each section took on stderr, as "time <section> <seconds>",
// for make bench. Each report covers the time since the previous one.
class Timer {
 public:
  void report(const char* section) {
    auto now = std::chrono::steady_clock::now();
    std::chrono::duration<double> elapsed = now - start;
    std::cerr << "time " << section << " " << elapsed.count() << "\n";
    start = std::chrono::steady_clock::now();
  }

 private:
  std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
};
