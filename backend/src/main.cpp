#include "hft/analytics.hpp"
#include "hft/data.hpp"
#include "hft/replay.hpp"
#include "hft/ws_server.hpp"

#include <filesystem>
#include <iostream>

int main(int argc, char **argv) {
  using namespace hft;
  const std::filesystem::path input = argc > 1 ? argv[1] : "data/synthetic/events.csv";
  const bool serve = argc > 2 && std::string(argv[2]) == "--serve";
  auto events = std::filesystem::exists(input) ? load_events(input) : synthetic_events();
  std::filesystem::create_directories("out");
  write_events_csv("out/normalized_events.csv", events);
  auto result = replay(events, {MarketMakingStrategy{}, ImbalanceStrategy{}}, ExecutionConfig{});
  const auto metrics = benchmark(result);
  write_benchmark_csv("out/benchmark.csv", metrics);
  write_metrics_json("out/metrics.json", metrics_json(result, metrics));
  for (const auto &state : result.strategies) write_fills_csv("out/fills_" + state.name + ".csv", state.fills);
  std::cout << metrics_json(result, metrics) << '\n';
  if (serve) return serve_ws(9001, std::move(result));
  return 0;
}
