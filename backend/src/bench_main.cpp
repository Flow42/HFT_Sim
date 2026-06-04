#include "hft/analytics.hpp"
#include "hft/data.hpp"
#include "hft/replay.hpp"

#include <filesystem>
#include <iostream>

int main() {
  using namespace hft;
  std::filesystem::create_directories("out");
  const auto events = synthetic_events(2'000);
  const auto result = replay(events, {MarketMakingStrategy{}, ImbalanceStrategy{}}, ExecutionConfig{});
  const auto metrics = benchmark(result);
  write_benchmark_csv("out/benchmark.csv", metrics);
  write_metrics_json("out/metrics.json", metrics_json(result, metrics));
  std::cout << metrics_json(result, metrics) << '\n';
}
