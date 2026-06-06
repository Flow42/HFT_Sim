#pragma once

#include "hft/types.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace hft {

struct SimAssetConfig {
  std::string symbol;
  Price initial_price{};
};

struct SimulationConfig {
  std::uint64_t seed{42};
  std::size_t samples{5'000};
  TraderConfig trader;
  double fee_bps{0.5};
  std::string strategy{"market_making"};
  std::vector<SimAssetConfig> assets;
};

struct ExchangeState {
  TimestampNs ts{};
  std::string symbol;
  Price bid{};
  Price ask{};
  Price mid{};
  Qty bid_qty{};
  Qty ask_qty{};
  double volatility{};
  double order_flow_imbalance{};
  double trade_intensity{};
  double signal{};
};

struct TraderEvent {
  TimestampNs ts{};
  std::string symbol;
  std::string strategy;
  Side side{};
  Price price{};
  Qty qty{};
  bool filled{};
  std::int64_t fee{};
  Qty inventory{};
  std::int64_t cash{};
  std::int64_t equity{};
  std::int64_t pnl{};
  std::int64_t latency_ns{};
};

struct SimulationResult {
  SimulationConfig config;
  std::vector<ExchangeState> states;
  std::vector<TraderEvent> trader_events;
  std::string json;
};

[[nodiscard]] SimulationResult run_simulation(SimulationConfig config);
[[nodiscard]] std::string simulation_json(const SimulationResult &result);
void write_trader_events_csv(const std::filesystem::path &path, const std::vector<TraderEvent> &events);

} // namespace hft
