#include "hft/execution.hpp"

#include <algorithm>
#include <cmath>

namespace hft {

ExecutionSimulator::ExecutionSimulator(ExecutionConfig config) : config_(config) {}

std::vector<Fill> ExecutionSimulator::execute(const OrderIntent &intent, const OrderBook &book) const {
  const auto top = book.top();
  if (!top.bid || !top.ask || intent.qty <= 0) return {};
  const bool crosses = intent.side == Side::buy ? intent.price >= top.ask->price : intent.price <= top.bid->price;
  if (!crosses) return {};
  const auto level = intent.side == Side::buy ? *top.ask : *top.bid;
  const Qty fill_qty = std::min({intent.qty, level.qty, config_.max_fill_qty});
  const double slip = config_.slippage_bps / 10'000.0;
  Price fill_price = level.price;
  fill_price += static_cast<Price>(std::llround(static_cast<double>(fill_price) * slip *
                                                (intent.side == Side::buy ? 1.0 : -1.0)));
  const auto notional = static_cast<double>(fill_price) * static_cast<double>(fill_qty) /
                        static_cast<double>(qty_scale);
  const auto fee = static_cast<std::int64_t>(std::llround(notional * config_.fee_bps / 10'000.0));
  return {Fill{intent.ts + config_.latency_ns, intent.strategy_id, intent.side, fill_price, fill_qty, fee}};
}

void apply_fill(StrategyState &state, const Fill &fill, Price mark_price) {
  const auto notional = static_cast<std::int64_t>((fill.price * fill.qty) / qty_scale);
  if (fill.side == Side::buy) {
    state.inventory += fill.qty;
    state.cash -= notional + fill.fee;
  } else {
    state.inventory -= fill.qty;
    state.cash += notional - fill.fee;
  }
  state.fills.push_back(fill);
  state.realized_pnl = mark_to_market(state, mark_price);
}

std::int64_t mark_to_market(const StrategyState &state, Price mark_price) {
  return state.cash + (state.inventory * mark_price) / qty_scale;
}

} // namespace hft
