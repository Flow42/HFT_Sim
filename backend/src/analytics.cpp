#include "hft/analytics.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <numeric>
#include <sstream>

namespace hft {
namespace {

[[nodiscard]] double sharpe_from_curve(const std::vector<std::int64_t> &curve) {
  if (curve.size() < 3) return 0.0;
  std::vector<double> returns;
  returns.reserve(curve.size() - 1);
  for (std::size_t i = 1; i < curve.size(); ++i) {
    returns.push_back(static_cast<double>(curve[i] - curve[i - 1]));
  }
  const auto mean = std::accumulate(returns.begin(), returns.end(), 0.0) / static_cast<double>(returns.size());
  double var = 0.0;
  for (const auto value : returns) var += (value - mean) * (value - mean);
  var /= static_cast<double>(returns.size());
  return var <= 0.0 ? 0.0 : mean / std::sqrt(var) * std::sqrt(252.0);
}

[[nodiscard]] double max_drawdown(const std::vector<std::int64_t> &curve) {
  if (curve.empty()) return 0.0;
  auto peak = curve.front();
  auto dd = std::int64_t{};
  for (const auto value : curve) {
    peak = std::max(peak, value);
    dd = std::min(dd, value - peak);
  }
  return static_cast<double>(-dd) / static_cast<double>(price_scale);
}

} // namespace

std::vector<StrategyMetrics> benchmark(const ReplayResult &result) {
  std::vector<StrategyMetrics> out;
  out.reserve(result.strategies.size());
  for (const auto &state : result.strategies) {
    const auto net = state.equity_curve.empty() ? state.realized_pnl : state.equity_curve.back();
    double inv_risk = 0.0;
    for (const auto &fill : state.fills) inv_risk += std::abs(static_cast<double>(fill.qty));
    inv_risk = state.fills.empty() ? 0.0 : inv_risk / static_cast<double>(state.fills.size() * qty_scale);
    const double fill_ratio = state.orders.empty() ? 0.0
                                                   : static_cast<double>(state.fills.size()) /
                                                         static_cast<double>(state.orders.size());
    out.push_back(StrategyMetrics{state.name, net, sharpe_from_curve(state.equity_curve),
                                  max_drawdown(state.equity_curve), fill_ratio, inv_risk, 0.0, 0.0});
  }
  std::sort(out.begin(), out.end(), [](const auto &lhs, const auto &rhs) { return lhs.net_pnl > rhs.net_pnl; });
  return out;
}

std::string metrics_json(const ReplayResult &result, const std::vector<StrategyMetrics> &metrics) {
  std::ostringstream out;
  out << "{\"events_per_sec\":" << result.events_per_sec << ",\"decision_latency_ns\":"
      << result.decision_latency_ns << ",\"order_latency_ns\":" << result.order_latency_ns
      << ",\"strategies\":[";
  bool first = true;
  for (const auto &m : metrics) {
    if (!first) out << ',';
    first = false;
    out << "{\"name\":\"" << m.name << "\",\"net_pnl\":" << to_double_price(m.net_pnl)
        << ",\"sharpe\":" << m.sharpe << ",\"max_drawdown\":" << m.max_drawdown
        << ",\"fill_ratio\":" << m.fill_ratio << ",\"inventory_risk\":" << m.inventory_risk
        << ",\"signal_precision\":" << m.signal_precision << ",\"signal_recall\":" << m.signal_recall << '}';
  }
  out << "]}";
  return out.str();
}

void write_benchmark_csv(const std::filesystem::path &path, const std::vector<StrategyMetrics> &metrics) {
  std::ofstream out(path);
  out << "rank,name,net_pnl,sharpe,max_drawdown,fill_ratio,inventory_risk,signal_precision,signal_recall\n";
  std::size_t rank = 1;
  for (const auto &m : metrics) {
    out << rank++ << ',' << m.name << ',' << to_double_price(m.net_pnl) << ',' << m.sharpe << ','
        << m.max_drawdown << ',' << m.fill_ratio << ',' << m.inventory_risk << ','
        << m.signal_precision << ',' << m.signal_recall << '\n';
  }
}

} // namespace hft
