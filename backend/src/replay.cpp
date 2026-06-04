#include "hft/replay.hpp"

#include "hft/analytics.hpp"

#include <algorithm>
#include <chrono>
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

} // namespace

ReplayResult replay(std::vector<MarketEvent> events, std::vector<Strategy> strategies,
                    ExecutionConfig execution_config) {
  std::stable_sort(events.begin(), events.end(), [](const auto &lhs, const auto &rhs) {
    if (lhs.ts != rhs.ts) return lhs.ts < rhs.ts;
    return lhs.order_id < rhs.order_id;
  });

  ReplayResult result;
  result.events = events;
  result.strategies.reserve(strategies.size());
  for (const auto &strategy : strategies) {
    auto state = StrategyState{};
    state.name = strategy_name(strategy);
    result.strategies.push_back(std::move(state));
  }

  OrderBook book;
  ExecutionSimulator execution(execution_config);
  std::unordered_map<std::uint32_t, std::size_t> by_id;
  for (std::size_t i = 0; i < strategies.size(); ++i) by_id[strategy_id(strategies[i])] = i;

  auto decision_ns = std::int64_t{};
  auto order_ns = std::int64_t{};
  auto decisions = std::int64_t{};
  auto orders = std::int64_t{};
  const auto start = std::chrono::steady_clock::now();

  for (const auto &event : events) {
    book.apply(event);
    if (event.type == EventType::trade) {
      result.trades.push_back(Trade{event.ts, event.side, event.price, event.qty});
    }
    const auto mark = book.top().mid();
    for (std::size_t i = 0; i < strategies.size(); ++i) {
      const auto decision_start = std::chrono::steady_clock::now();
      auto sigs = signals(strategies[i], event.ts, book);
      auto intents = decide(strategies[i], event.ts, book, result.strategies[i]);
      const auto decision_end = std::chrono::steady_clock::now();
      decision_ns += std::chrono::duration_cast<std::chrono::nanoseconds>(decision_end - decision_start).count();
      ++decisions;
      result.strategies[i].signals.insert(result.strategies[i].signals.end(), sigs.begin(), sigs.end());
      for (const auto &intent : intents) {
        result.strategies[i].orders.push_back(intent);
        const auto order_start = std::chrono::steady_clock::now();
        for (const auto &fill : execution.execute(intent, book)) {
          if (const auto found = by_id.find(fill.strategy_id); found != by_id.end()) {
            apply_fill(result.strategies[found->second], fill, mark);
          }
        }
        const auto order_end = std::chrono::steady_clock::now();
        order_ns += std::chrono::duration_cast<std::chrono::nanoseconds>(order_end - order_start).count();
        ++orders;
      }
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
                          metrics_json(result, benchmark(result)) + '}';
  return result;
}

} // namespace hft
