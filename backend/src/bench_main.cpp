#include "hft/analytics.hpp"
#include "hft/data.hpp"
#include "hft/replay.hpp"
#include "hft/simulation.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>
#include <cmath>
#include <string_view>
#include <vector>

namespace {

[[nodiscard]] double average_latency(const std::vector<hft::TraderEvent> &events) {
  if (events.empty()) return 0.0;
  const auto total = std::accumulate(events.begin(), events.end(), 0.0, [](double sum, const auto &event) {
    return sum + static_cast<double>(event.latency_ns);
  });
  return total / static_cast<double>(events.size());
}

[[nodiscard]] double p95_latency(std::vector<hft::TraderEvent> events) {
  if (events.empty()) return 0.0;
  std::sort(events.begin(), events.end(), [](const auto &lhs, const auto &rhs) {
    return lhs.latency_ns < rhs.latency_ns;
  });
  return static_cast<double>(events[static_cast<std::size_t>((events.size() - 1) * 0.95)].latency_ns);
}

[[nodiscard]] double fill_ratio(const std::vector<hft::TraderEvent> &events) {
  if (events.empty()) return 0.0;
  const auto fills = std::count_if(events.begin(), events.end(), [](const auto &event) { return event.filled; });
  return static_cast<double>(fills) / static_cast<double>(events.size());
}

[[nodiscard]] double max_drawdown(const std::vector<hft::TraderEvent> &events) {
  if (events.empty()) return 0.0;
  auto peak = events.front().equity;
  auto drawdown = std::int64_t{};
  for (const auto &event : events) {
    peak = std::max(peak, event.equity);
    drawdown = std::min(drawdown, event.equity - peak);
  }
  return hft::to_double_price(-drawdown);
}

[[nodiscard]] double sharpe_like(const std::vector<hft::TraderEvent> &events) {
  if (events.size() < 3) return 0.0;
  std::vector<double> returns;
  returns.reserve(events.size() - 1);
  for (std::size_t i = 1; i < events.size(); ++i) {
    returns.push_back(static_cast<double>(events[i].equity - events[i - 1].equity));
  }
  const auto mean = std::accumulate(returns.begin(), returns.end(), 0.0) / static_cast<double>(returns.size());
  double variance{};
  for (const auto value : returns) variance += (value - mean) * (value - mean);
  variance /= static_cast<double>(returns.size());
  return variance <= 0.0 ? 0.0 : mean / std::sqrt(variance);
}

[[nodiscard]] std::int64_t ending_equity(const hft::SimulationResult &result) {
  if (result.trader_events.empty()) return result.config.trader.starting_cash;
  return result.trader_events.back().equity;
}

} // namespace

int main() {
  using namespace hft;
  std::filesystem::create_directories("out");
  const auto events = synthetic_events(2'000);
  const auto result = replay(events, {MarketMakingStrategy{}, ImbalanceStrategy{}}, ExecutionConfig{});
  const auto metrics = benchmark(result);
  write_benchmark_csv("out/benchmark.csv", metrics);
  write_metrics_json("out/metrics.json", metrics_json(result, metrics));
  std::cout << metrics_json(result, metrics) << '\n';

  std::ofstream sim_out("out/simulation_benchmark.csv");
  sim_out << "strategy,seed,budget,assets,samples,fee_bps,ending_equity,net_pnl,return_pct,sharpe_like,max_drawdown,fill_ratio,"
             "avg_latency_ns,p95_latency_ns,trader_events\n";
  const std::vector<std::string_view> strategies{"market_making", "order_book_imbalance", "trend_following"};
  const std::vector<std::uint64_t> seeds{7, 42, 99};
  const std::vector<Price> budgets{parse_price("25000.00"), parse_price("100000.00")};
  for (const auto strategy : strategies) {
    for (const auto seed : seeds) {
      for (const auto budget : budgets) {
        auto config = SimulationConfig{};
        config.seed = seed;
        config.samples = 5'000;
        config.strategy = std::string(strategy);
        config.trader.starting_cash = budget;
        config.assets = {{"BTCUSDT", parse_price("42283.58")}, {"ETHUSDT", parse_price("2281.87")}};
        const auto sim = run_simulation(config);
        const auto equity = ending_equity(sim);
        const auto pnl = equity - config.trader.starting_cash;
        const auto ret = static_cast<double>(pnl) / static_cast<double>(config.trader.starting_cash);
        sim_out << strategy << ',' << seed << ',' << to_double_price(budget) << ",BTCUSDT|ETHUSDT,"
                << config.samples << ',' << config.fee_bps << ',' << to_double_price(equity) << ','
                << to_double_price(pnl) << ',' << ret << ',' << sharpe_like(sim.trader_events) << ','
                << max_drawdown(sim.trader_events) << ',' << fill_ratio(sim.trader_events) << ','
                << average_latency(sim.trader_events) << ',' << p95_latency(sim.trader_events) << ','
                << sim.trader_events.size() << '\n';
      }
    }
  }
}
