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

[[nodiscard]] double budget_utilization(const ReplayResult &result, const StrategyState &state) {
  if (state.starting_cash <= 0) return 0.0;
  const auto count = std::min(state.inventory_curve.size(), result.market_points.size());
  std::int64_t max_exposure{};
  for (std::size_t i = 0; i < count; ++i) {
    const auto inventory = state.inventory_curve[i] < 0 ? -state.inventory_curve[i] : state.inventory_curve[i];
    const auto exposure = static_cast<std::int64_t>((inventory * result.market_points[i].mid) / qty_scale);
    max_exposure = std::max(max_exposure, exposure);
  }
  return static_cast<double>(max_exposure) / static_cast<double>(state.starting_cash);
}

} // namespace

std::vector<StrategyMetrics> benchmark(const ReplayResult &result) {
  std::vector<StrategyMetrics> out;
  out.reserve(result.strategies.size());
  for (const auto &state : result.strategies) {
    const auto ending_equity = state.equity_curve.empty() ? mark_to_market(state, 0) : state.equity_curve.back();
    const auto net = ending_equity - state.starting_cash;
    double inv_risk = 0.0;
    for (const auto &fill : state.fills) inv_risk += std::abs(static_cast<double>(fill.qty));
    inv_risk = state.fills.empty() ? 0.0 : inv_risk / static_cast<double>(state.fills.size() * qty_scale);
    const double fill_ratio = state.orders.empty() ? 0.0
                                                   : static_cast<double>(state.fills.size()) /
                                                         static_cast<double>(state.orders.size());
    const auto return_pct = state.starting_cash == 0 ? 0.0
                                                     : static_cast<double>(net) / static_cast<double>(state.starting_cash);
    out.push_back(StrategyMetrics{state.name, state.trader_name, state.starting_cash, ending_equity, net, return_pct,
                                  sharpe_from_curve(state.equity_curve), max_drawdown(state.equity_curve),
                                  fill_ratio, inv_risk, budget_utilization(result, state), state.orders.size(),
                                  state.rejected_orders, 0.0, 0.0});
  }
  std::sort(out.begin(), out.end(), [](const auto &lhs, const auto &rhs) { return lhs.net_pnl > rhs.net_pnl; });
  return out;
}

std::string metrics_json(const ReplayResult &result, const std::vector<StrategyMetrics> &metrics) {
  std::ostringstream out;
  out << "{\"trader\":{\"name\":\"" << result.trader.name << "\",\"starting_cash\":"
      << to_double_price(result.trader.starting_cash) << "},\"events_per_sec\":" << result.events_per_sec << ",\"decision_latency_ns\":"
      << result.decision_latency_ns << ",\"order_latency_ns\":" << result.order_latency_ns
      << ",\"strategies\":[";
  bool first = true;
  for (const auto &m : metrics) {
    if (!first) out << ',';
    first = false;
    out << "{\"name\":\"" << m.name << "\",\"trader_name\":\"" << m.trader_name
        << "\",\"starting_cash\":" << to_double_price(m.starting_cash)
        << ",\"ending_equity\":" << to_double_price(m.ending_equity)
        << ",\"net_pnl\":" << to_double_price(m.net_pnl)
        << ",\"return_pct\":" << m.return_pct
        << ",\"sharpe\":" << m.sharpe << ",\"max_drawdown\":" << m.max_drawdown
        << ",\"fill_ratio\":" << m.fill_ratio << ",\"inventory_risk\":" << m.inventory_risk
        << ",\"budget_utilization\":" << m.budget_utilization
        << ",\"submitted_orders\":" << m.submitted_orders
        << ",\"rejected_orders\":" << m.rejected_orders
        << ",\"signal_precision\":" << m.signal_precision << ",\"signal_recall\":" << m.signal_recall << '}';
  }
  out << "]}";
  return out.str();
}

void write_benchmark_csv(const std::filesystem::path &path, const std::vector<StrategyMetrics> &metrics) {
  std::ofstream out(path);
  out << "rank,trader,name,starting_cash,ending_equity,net_pnl,return_pct,sharpe,max_drawdown,fill_ratio,"
         "inventory_risk,budget_utilization,submitted_orders,rejected_orders,signal_precision,signal_recall\n";
  std::size_t rank = 1;
  for (const auto &m : metrics) {
    out << rank++ << ',' << m.trader_name << ',' << m.name << ',' << to_double_price(m.starting_cash)
        << ',' << to_double_price(m.ending_equity) << ',' << to_double_price(m.net_pnl) << ','
        << m.return_pct << ',' << m.sharpe << ',' << m.max_drawdown << ',' << m.fill_ratio << ','
        << m.inventory_risk << ',' << m.budget_utilization << ',' << m.submitted_orders << ','
        << m.rejected_orders << ',' << m.signal_precision << ',' << m.signal_recall << '\n';
  }
}

} // namespace hft
