#pragma once

#include "hft/order_book.hpp"

#include <vector>

namespace hft {

struct ExecutionConfig {
  TimestampNs latency_ns{250'000};
  double fee_bps{0.5};
  double slippage_bps{0.2};
  Qty max_fill_qty{5 * qty_scale};
};

class ExecutionSimulator {
public:
  explicit ExecutionSimulator(ExecutionConfig config);
  [[nodiscard]] std::vector<Fill> execute(const OrderIntent &intent, const OrderBook &book) const;

private:
  ExecutionConfig config_;
};

void apply_fill(StrategyState &state, const Fill &fill, Price mark_price);
[[nodiscard]] std::int64_t mark_to_market(const StrategyState &state, Price mark_price);

} // namespace hft
