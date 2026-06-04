#pragma once

#include "hft/order_book.hpp"
#include "hft/types.hpp"

#include <variant>

namespace hft {

struct MarketMakingConfig {
  std::uint32_t strategy_id{1};
  Price half_spread{50};
  Qty quote_qty{qty_scale};
  Qty inventory_limit{10 * qty_scale};
};

struct ImbalanceConfig {
  std::uint32_t strategy_id{2};
  double threshold{0.25};
  Qty order_qty{qty_scale};
  std::size_t levels{3};
};

struct MarketMakingStrategy {
  MarketMakingConfig config;
};

struct ImbalanceStrategy {
  ImbalanceConfig config;
};

using Strategy = std::variant<MarketMakingStrategy, ImbalanceStrategy>;

[[nodiscard]] std::string strategy_name(const Strategy &strategy);
[[nodiscard]] std::uint32_t strategy_id(const Strategy &strategy);
[[nodiscard]] std::vector<OrderIntent> decide(const Strategy &strategy, TimestampNs ts, const OrderBook &book,
                                              const StrategyState &state);
[[nodiscard]] std::vector<Signal> signals(const Strategy &strategy, TimestampNs ts, const OrderBook &book);

} // namespace hft
