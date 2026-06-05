#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace hft {

using TimestampNs = std::int64_t;
using Price = std::int64_t; // fixed point, 1e-4 currency units
using Qty = std::int64_t;   // fixed point, 1e-6 asset units

constexpr Price price_scale = 10'000;
constexpr Qty qty_scale = 1'000'000;

enum class Side : std::uint8_t { buy, sell };
enum class EventType : std::uint8_t { add, modify, cancel, trade };

struct MarketEvent {
  TimestampNs ts{};
  EventType type{};
  Side side{};
  Price price{};
  Qty qty{};
  std::uint64_t order_id{};
};

struct Trade {
  TimestampNs ts{};
  Side aggressor{};
  Price price{};
  Qty qty{};
};

struct OrderIntent {
  TimestampNs ts{};
  Side side{};
  Price price{};
  Qty qty{};
  std::uint32_t strategy_id{};
};

struct Fill {
  TimestampNs ts{};
  std::uint32_t strategy_id{};
  Side side{};
  Price price{};
  Qty qty{};
  std::int64_t fee{};
};

struct Signal {
  TimestampNs ts{};
  std::uint32_t strategy_id{};
  double value{};
  bool predicts_up{};
};

struct StrategyState {
  std::string name;
  Qty inventory{};
  std::int64_t cash{};
  std::int64_t realized_pnl{};
  std::vector<Signal> signals;
  std::vector<OrderIntent> orders;
  std::vector<Fill> fills;
  std::vector<Qty> inventory_curve;
  std::vector<std::int64_t> equity_curve;
};

[[nodiscard]] constexpr Side opposite(Side side) {
  return side == Side::buy ? Side::sell : Side::buy;
}

[[nodiscard]] double to_double_price(Price price);
[[nodiscard]] double to_double_qty(Qty qty);
[[nodiscard]] Price parse_price(std::string_view text);
[[nodiscard]] Qty parse_qty(std::string_view text);
[[nodiscard]] std::string fmt_price(Price price);
[[nodiscard]] std::string fmt_qty(Qty qty);

} // namespace hft
