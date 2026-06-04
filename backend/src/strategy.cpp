#include "hft/strategy.hpp"

#include <cmath>

namespace hft {

std::string strategy_name(const Strategy &strategy) {
  return std::visit([](const auto &s) -> std::string {
    using T = std::decay_t<decltype(s)>;
    if constexpr (std::is_same_v<T, MarketMakingStrategy>) return "market_making";
    return "order_book_imbalance";
  }, strategy);
}

std::uint32_t strategy_id(const Strategy &strategy) {
  return std::visit([](const auto &s) { return s.config.strategy_id; }, strategy);
}

std::vector<Signal> signals(const Strategy &strategy, TimestampNs ts, const OrderBook &book) {
  return std::visit([&](const auto &s) -> std::vector<Signal> {
    using T = std::decay_t<decltype(s)>;
    const auto top = book.top();
    if (!top.bid || !top.ask) return {};
    if constexpr (std::is_same_v<T, ImbalanceStrategy>) {
      const auto bid_qty = static_cast<double>(book.depth_qty(Side::buy, s.config.levels));
      const auto ask_qty = static_cast<double>(book.depth_qty(Side::sell, s.config.levels));
      const auto denom = bid_qty + ask_qty;
      if (denom <= 0.0) return {};
      const auto imbalance = (bid_qty - ask_qty) / denom;
      return {Signal{ts, s.config.strategy_id, imbalance, imbalance > 0.0}};
    } else {
      return {Signal{ts, s.config.strategy_id, static_cast<double>(top.spread()), top.spread() > 0}};
    }
  }, strategy);
}

std::vector<OrderIntent> decide(const Strategy &strategy, TimestampNs ts, const OrderBook &book,
                                const StrategyState &state) {
  return std::visit([&](const auto &s) -> std::vector<OrderIntent> {
    using T = std::decay_t<decltype(s)>;
    const auto top = book.top();
    if (!top.bid || !top.ask) return {};
    if constexpr (std::is_same_v<T, MarketMakingStrategy>) {
      const auto mid = top.mid();
      std::vector<OrderIntent> orders;
      if (state.inventory < s.config.inventory_limit) {
        orders.push_back({ts, Side::buy, mid - s.config.half_spread, s.config.quote_qty, s.config.strategy_id});
      }
      if (state.inventory > -s.config.inventory_limit) {
        orders.push_back({ts, Side::sell, mid + s.config.half_spread, s.config.quote_qty, s.config.strategy_id});
      }
      return orders;
    } else {
      const auto sig = signals(strategy, ts, book);
      if (sig.empty() || std::abs(sig.front().value) < s.config.threshold) return {};
      const Side side = sig.front().value > 0.0 ? Side::buy : Side::sell;
      const Price px = side == Side::buy ? top.ask->price : top.bid->price;
      return {OrderIntent{ts, side, px, s.config.order_qty, s.config.strategy_id}};
    }
  }, strategy);
}

} // namespace hft
