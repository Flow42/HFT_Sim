#pragma once

#include "hft/replay.hpp"

#include <filesystem>

namespace hft {

struct StrategyMetrics {
  std::string name;
  std::int64_t net_pnl{};
  double sharpe{};
  double max_drawdown{};
  double fill_ratio{};
  double inventory_risk{};
  double signal_precision{};
  double signal_recall{};
};

[[nodiscard]] std::vector<StrategyMetrics> benchmark(const ReplayResult &result);
[[nodiscard]] std::string metrics_json(const ReplayResult &result, const std::vector<StrategyMetrics> &metrics);
void write_benchmark_csv(const std::filesystem::path &path, const std::vector<StrategyMetrics> &metrics);

} // namespace hft
