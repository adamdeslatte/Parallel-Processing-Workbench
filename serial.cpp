#include <iostream>
#include <vector>
#include <random>

using namespace std;

double dot_product(const vector<double>& v1, const vector<double>& v2) {
  if (v1.size() != v2.size()) {
    throw std::runtime_error("Vectors must be equal size to take dot product.");
  }
  
  double sum = 0;

  for (int i = 0; i < v1.size() && i < v2.size(); i++) {
    sum += v1[i] * v2[i];
  }

  return sum;
}

double monte_carlo() {
  random_device rd;
  mt19937 gen(rd());

  uniform_real_distribution<double> dis(0.0,1.0);

  double inside = 0;
  double outside = 0;

  for (int i = 0; i < 1000; i++) {
    double x = dis(gen);
    double y = dis(gen);

    if (x * x + y * y <= 1.0) {
      inside++;
    } else {
      outside++;
    }
  }
  return 4.0 * inside / (inside + outside);
}

int main() {
  int N;
  cin >> N;
  vector<double> v1(N);
  vector<double> v2(N);

  for(auto& i: v1) cin >> i;
  for(auto& i: v2) cin >> i;

  cout << dot_product(v1, v2) << "\n";
  cout << monte_carlo() << "\n";
}
