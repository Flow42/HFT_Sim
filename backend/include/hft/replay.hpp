#pragma once

#include "hft/execution.hpp"
#include "hft/strategy.hpp"

#include <string>

namespace hft {

struct MarketPoint {
  TimestampNs ts{};
  Price bid{};
  Price ask{};
  Price mid{};
  Qty bid_liquidity{};
  Qty ask_liquidity{};
};

struct ReplayResult {
  TraderConfig trader;
  std::vector<MarketEvent> events;
  std::vector<Trade> trades;
  std::vector<MarketPoint> market_points;
  std::vector<StrategyState> strategies;
  std::int64_t events_per_sec{};
  std::int64_t decision_latency_ns{};
  std::int64_t order_latency_ns{};
  std::string telemetry_json;
};

[[nodiscard]] ReplayResult replay(std::vector<MarketEvent> events, std::vector<Strategy> strategies,
                                  ExecutionConfig execution_config, TraderConfig trader = {});

} // namespace hft
