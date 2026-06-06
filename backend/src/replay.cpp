#include "hft/replay.hpp"

#include "hft/analytics.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>
#include <unordered_map>

namespace hft {
namespace {

[[nodiscard]] std::string book_json(const OrderBook &book) {
  std::ostringstream out;
  out << "{\"bids\":[";
  bool first = true;
  for (const auto &level : book.bids(10)) {
    if (!first) out << ',';
    first = false;
    out << "{\"price\":" << to_double_price(level.price) << ",\"qty\":" << to_double_qty(level.qty) << '}';
  }
  out << "],\"asks\":[";
  first = true;
  for (const auto &level : book.asks(10)) {
    if (!first) out << ',';
    first = false;
    out << "{\"price\":" << to_double_price(level.price) << ",\"qty\":" << to_double_qty(level.qty) << '}';
  }
  out << "]}";
  return out.str();
}

[[nodiscard]] const StrategyState *find_strategy(const ReplayResult &result, std::string_view name) {
  const auto found = std::find_if(result.strategies.begin(), result.strategies.end(), [name](const auto &state) {
    return state.name == name;
  });
  return found == result.strategies.end() ? nullptr : &*found;
}

[[nodiscard]] std::string side_json(Side side) {
  return side == Side::buy ? "\"buy\"" : "\"sell\"";
}

[[nodiscard]] std::string dataset_stats_json(const ReplayResult &result) {
  std::size_t adds{};
  std::size_t modifies{};
  std::size_t cancels{};
  std::size_t trades{};
  Qty event_qty{};
  for (const auto &event : result.events) {
    event_qty += event.qty;
    switch (event.type) {
    case EventType::add: ++adds; break;
    case EventType::modify: ++modifies; break;
    case EventType::cancel: ++cancels; break;
    case EventType::trade: ++trades; break;
    }
  }

  Price min_mid{};
  Price max_mid{};
  long double mid_sum{};
  long double spread_sum{};
  long double bid_liquidity_sum{};
  long double ask_liquidity_sum{};
  if (!result.market_points.empty()) {
    min_mid = result.market_points.front().mid;
    max_mid = result.market_points.front().mid;
    for (const auto &point : result.market_points) {
      min_mid = std::min(min_mid, point.mid);
      max_mid = std::max(max_mid, point.mid);
      mid_sum += static_cast<long double>(point.mid);
      spread_sum += static_cast<long double>(point.ask - point.bid);
      bid_liquidity_sum += static_cast<long double>(point.bid_liquidity);
      ask_liquidity_sum += static_cast<long double>(point.ask_liquidity);
    }
  }

  const auto first_ts = result.events.empty() ? 0 : result.events.front().ts;
  const auto last_ts = result.events.empty() ? 0 : result.events.back().ts;
  const auto point_count = static_cast<long double>(std::max<std::size_t>(1, result.market_points.size()));

  std::ostringstream out;
  out << "{\"event_count\":" << result.events.size() << ",\"trade_count\":" << result.trades.size()
      << ",\"first_ts\":" << first_ts << ",\"last_ts\":" << last_ts
      << ",\"duration_ns\":" << (last_ts > first_ts ? last_ts - first_ts : 0)
      << ",\"add_count\":" << adds << ",\"modify_count\":" << modifies
      << ",\"cancel_count\":" << cancels << ",\"trade_event_count\":" << trades
      << ",\"avg_event_qty\":" << to_double_qty(result.events.empty() ? 0 : event_qty / static_cast<Qty>(result.events.size()))
      << ",\"book_points\":" << result.market_points.size()
      << ",\"min_mid\":" << to_double_price(min_mid)
      << ",\"max_mid\":" << to_double_price(max_mid)
      << ",\"avg_mid\":" << to_double_price(static_cast<Price>(mid_sum / point_count))
      << ",\"avg_spread\":" << to_double_price(static_cast<Price>(spread_sum / point_count))
      << ",\"avg_bid_liquidity\":" << to_double_qty(static_cast<Qty>(bid_liquidity_sum / point_count))
      << ",\"avg_ask_liquidity\":" << to_double_qty(static_cast<Qty>(ask_liquidity_sum / point_count)) << '}';
  return out.str();
}

[[nodiscard]] std::string market_making_json(const ReplayResult &result) {
  const auto *state = find_strategy(result, "market_making");
  std::ostringstream out;
  out << "{\"mid\":[";
  const auto point_start = result.market_points.size() > 240 ? result.market_points.size() - 240 : 0;
  for (std::size_t i = point_start; i < result.market_points.size(); ++i) {
    if (i != point_start) out << ',';
    const auto &point = result.market_points[i];
    out << "{\"ts\":" << point.ts << ",\"bid\":" << to_double_price(point.bid)
        << ",\"ask\":" << to_double_price(point.ask) << ",\"mid\":" << to_double_price(point.mid)
        << ",\"bid_liquidity\":" << to_double_qty(point.bid_liquidity)
        << ",\"ask_liquidity\":" << to_double_qty(point.ask_liquidity) << '}';
  }
  out << "],\"quotes\":[";
  if (state != nullptr) {
    const auto quote_start = state->orders.size() > 240 ? state->orders.size() - 240 : 0;
    bool first = true;
    for (std::size_t i = quote_start; i < state->orders.size(); ++i) {
      const auto &order = state->orders[i];
      if (!first) out << ',';
      first = false;
      out << "{\"ts\":" << order.ts << ",\"side\":" << side_json(order.side)
          << ",\"price\":" << to_double_price(order.price) << ",\"qty\":" << to_double_qty(order.qty) << '}';
    }
  }
  out << "],\"fills\":[";
  if (state != nullptr) {
    Qty inventory{};
    auto cash = state->starting_cash;
    bool first = true;
    const auto fill_start = state->fills.size() > 80 ? state->fills.size() - 80 : 0;
    for (std::size_t i = 0; i < state->fills.size(); ++i) {
      const auto &fill = state->fills[i];
      const auto notional = static_cast<std::int64_t>((fill.price * fill.qty) / qty_scale);
      if (fill.side == Side::buy) {
        inventory += fill.qty;
        cash -= notional + fill.fee;
      } else {
        inventory -= fill.qty;
        cash += notional - fill.fee;
      }
      if (i < fill_start) continue;
      const auto mark = fill.price;
      const auto pnl = cash + (inventory * mark) / qty_scale - state->starting_cash;
      if (!first) out << ',';
      first = false;
      out << "{\"ts\":" << fill.ts << ",\"side\":" << side_json(fill.side)
          << ",\"price\":" << to_double_price(fill.price) << ",\"qty\":" << to_double_qty(fill.qty)
          << ",\"fee\":" << to_double_price(fill.fee) << ",\"inventory\":" << to_double_qty(inventory)
          << ",\"pnl\":" << to_double_price(pnl) << '}';
    }
  }
  out << "],\"inventory\":[";
  if (state != nullptr) {
    const auto curve_start = state->equity_curve.size() > 240 ? state->equity_curve.size() - 240 : 0;
    for (std::size_t i = curve_start; i < state->equity_curve.size(); ++i) {
      if (i != curve_start) out << ',';
      const auto ts = i < result.market_points.size() ? result.market_points[i].ts : static_cast<TimestampNs>(i);
      const auto inventory = i < state->inventory_curve.size() ? state->inventory_curve[i] : state->inventory;
      out << "{\"ts\":" << ts << ",\"inventory\":" << to_double_qty(inventory)
          << ",\"pnl\":" << to_double_price(state->equity_curve[i] - state->starting_cash) << '}';
    }
  }
  out << "],\"decisions\":[";
  if (state != nullptr) {
    bool first = true;
    const auto order_start = state->orders.size() > 30 ? state->orders.size() - 30 : 0;
    for (std::size_t i = order_start; i < state->orders.size(); ++i) {
      const auto &order = state->orders[i];
      if (!first) out << ',';
      first = false;
      out << "{\"ts\":" << order.ts << ",\"kind\":\"quote\",\"side\":" << side_json(order.side)
          << ",\"price\":" << to_double_price(order.price) << ",\"message\":\""
          << (order.side == Side::buy ? "Posted bid quote" : "Posted ask quote") << "\"}";
    }
    const auto fill_start = state->fills.size() > 20 ? state->fills.size() - 20 : 0;
    for (std::size_t i = fill_start; i < state->fills.size(); ++i) {
      const auto &fill = state->fills[i];
      if (!first) out << ',';
      first = false;
      out << "{\"ts\":" << fill.ts << ",\"kind\":\"fill\",\"side\":" << side_json(fill.side)
          << ",\"price\":" << to_double_price(fill.price) << ",\"message\":\""
          << (fill.side == Side::buy ? "Bid filled" : "Ask filled") << "\"}";
    }
  }
  out << "]}";
  return out.str();
}

[[nodiscard]] std::vector<Fill> passive_fills(const std::vector<OrderIntent> &active_orders,
                                              const MarketEvent &trade,
                                              const ExecutionConfig &config) {
  if (trade.type != EventType::trade) return {};
  std::vector<Fill> fills;
  fills.reserve(active_orders.size());
  for (const auto &order : active_orders) {
    const bool crossed = order.side == Side::buy ? trade.side == Side::sell && trade.price <= order.price
                                                 : trade.side == Side::buy && trade.price >= order.price;
    if (!crossed) continue;
    const Qty fill_qty = std::min({order.qty, trade.qty, config.max_fill_qty});
    const auto notional = static_cast<double>(order.price) * static_cast<double>(fill_qty) /
                          static_cast<double>(qty_scale);
    const auto fee = static_cast<std::int64_t>(std::llround(notional * config.fee_bps / 10'000.0));
    fills.push_back(Fill{trade.ts + config.latency_ns, order.strategy_id, order.side, order.price, fill_qty, fee});
  }
  return fills;
}

[[nodiscard]] std::int64_t order_notional(Price price, Qty qty) {
  return static_cast<std::int64_t>((price * qty) / qty_scale);
}

[[nodiscard]] std::int64_t estimated_fee(Price price, Qty qty, const ExecutionConfig &config) {
  const auto notional = static_cast<double>(price) * static_cast<double>(qty) / static_cast<double>(qty_scale);
  return static_cast<std::int64_t>(std::llround(notional * config.fee_bps / 10'000.0));
}

[[nodiscard]] bool within_position_limit(const StrategyState &state, const OrderIntent &intent,
                                         const TraderConfig &trader) {
  if (trader.max_position <= 0) return true;
  const auto next_inventory = intent.side == Side::buy ? state.inventory + intent.qty : state.inventory - intent.qty;
  const auto abs_inventory = next_inventory < 0 ? -next_inventory : next_inventory;
  return abs_inventory <= trader.max_position;
}

[[nodiscard]] bool has_trader_budget(const StrategyState &state, const OrderIntent &intent,
                                     const ExecutionConfig &execution_config, const TraderConfig &trader) {
  if (intent.qty <= 0 || !within_position_limit(state, intent, trader)) return false;
  const auto fee = estimated_fee(intent.price, intent.qty, execution_config);
  if (intent.side == Side::buy) return state.cash >= order_notional(intent.price, intent.qty) + fee;
  if (!trader.allow_short && state.inventory < intent.qty) return false;
  const auto next_inventory = state.inventory - intent.qty;
  if (next_inventory >= 0 || trader.starting_cash <= 0) return true;
  const auto short_exposure = order_notional(intent.price, -next_inventory);
  return short_exposure <= trader.starting_cash;
}

[[nodiscard]] std::vector<OrderIntent> accepted_orders(StrategyState &state, const std::vector<OrderIntent> &intents,
                                                       const ExecutionConfig &execution_config,
                                                       const TraderConfig &trader) {
  std::vector<OrderIntent> accepted;
  accepted.reserve(intents.size());
  for (const auto &intent : intents) {
    if (has_trader_budget(state, intent, execution_config, trader)) {
      accepted.push_back(intent);
    } else {
      ++state.rejected_orders;
    }
  }
  return accepted;
}

} // namespace

ReplayResult replay(std::vector<MarketEvent> events, std::vector<Strategy> strategies,
                    ExecutionConfig execution_config, TraderConfig trader) {
  std::stable_sort(events.begin(), events.end(), [](const auto &lhs, const auto &rhs) {
    if (lhs.ts != rhs.ts) return lhs.ts < rhs.ts;
    return lhs.order_id < rhs.order_id;
  });

  ReplayResult result;
  result.trader = trader;
  result.events = events;
  result.strategies.reserve(strategies.size());
  for (const auto &strategy : strategies) {
    auto state = StrategyState{};
    state.name = strategy_name(strategy);
    state.trader_name = trader.name;
    state.starting_cash = trader.starting_cash;
    state.cash = trader.starting_cash;
    result.strategies.push_back(std::move(state));
  }

  OrderBook book;
  ExecutionSimulator execution(execution_config);
  std::unordered_map<std::uint32_t, std::size_t> by_id;
  for (std::size_t i = 0; i < strategies.size(); ++i) by_id[strategy_id(strategies[i])] = i;
  std::vector<std::vector<OrderIntent>> active_orders(strategies.size());

  auto decision_ns = std::int64_t{};
  auto order_ns = std::int64_t{};
  auto decisions = std::int64_t{};
  auto orders = std::int64_t{};
  const auto start = std::chrono::steady_clock::now();

  for (const auto &event : events) {
    book.apply(event);
    const auto top = book.top();
    const auto mark = top.mid();
    if (event.type == EventType::trade) {
      result.trades.push_back(Trade{event.ts, event.side, event.price, event.qty});
      for (std::size_t i = 0; i < active_orders.size(); ++i) {
        for (const auto &fill : passive_fills(active_orders[i], event, execution_config)) {
          apply_fill(result.strategies[i], fill, mark);
        }
        active_orders[i].clear();
      }
    }
    if (top.bid && top.ask) {
      result.market_points.push_back(MarketPoint{event.ts, top.bid->price, top.ask->price, top.mid(),
                                                 book.depth_qty(Side::buy, 10),
                                                 book.depth_qty(Side::sell, 10)});
    }
    for (std::size_t i = 0; i < strategies.size(); ++i) {
      const auto decision_start = std::chrono::steady_clock::now();
      auto sigs = signals(strategies[i], event.ts, book);
      auto intents = accepted_orders(result.strategies[i], decide(strategies[i], event.ts, book, result.strategies[i]),
                                     execution_config, trader);
      const auto decision_end = std::chrono::steady_clock::now();
      decision_ns += std::chrono::duration_cast<std::chrono::nanoseconds>(decision_end - decision_start).count();
      ++decisions;
      result.strategies[i].signals.insert(result.strategies[i].signals.end(), sigs.begin(), sigs.end());
      active_orders[i].clear();
      for (const auto &intent : intents) {
        result.strategies[i].orders.push_back(intent);
        const auto order_start = std::chrono::steady_clock::now();
        bool immediately_filled = false;
        for (const auto &fill : execution.execute(intent, book)) {
          immediately_filled = true;
          if (const auto found = by_id.find(fill.strategy_id); found != by_id.end()) {
            apply_fill(result.strategies[found->second], fill, mark);
          }
        }
        if (!immediately_filled) active_orders[i].push_back(intent);
        const auto order_end = std::chrono::steady_clock::now();
        order_ns += std::chrono::duration_cast<std::chrono::nanoseconds>(order_end - order_start).count();
        ++orders;
      }
      result.strategies[i].inventory_curve.push_back(result.strategies[i].inventory);
      result.strategies[i].equity_curve.push_back(mark_to_market(result.strategies[i], mark));
    }
  }

  const auto elapsed = std::chrono::steady_clock::now() - start;
  const auto elapsed_ns = std::max<std::int64_t>(
      1, std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count());
  result.events_per_sec = static_cast<std::int64_t>((static_cast<long double>(events.size()) * 1'000'000'000.0L) /
                                                    static_cast<long double>(elapsed_ns));
  result.decision_latency_ns = decisions > 0 ? decision_ns / decisions : 0;
  result.order_latency_ns = orders > 0 ? order_ns / orders : 0;
  result.telemetry_json = "{\"type\":\"snapshot\",\"book\":" + book_json(book) + ",\"metrics\":" +
                          metrics_json(result, benchmark(result)) + ",\"dataset_stats\":" +
                          dataset_stats_json(result) + ",\"market_making\":" +
                          market_making_json(result) + '}';
  return result;
}

} // namespace hft
