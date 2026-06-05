#include "hft/analytics.hpp"
#include "hft/data.hpp"
#include "hft/execution.hpp"
#include "hft/order_book.hpp"
#include "hft/replay.hpp"
#include "hft/strategy.hpp"

#include <cstdlib>
#include <algorithm>
#include <filesystem>
#include <iostream>

#define REQUIRE(expr) do { if (!(expr)) { std::cerr << "FAIL " << __FILE__ << ':' << __LINE__ << " " #expr "\n"; return 1; } } while (false)

int main() {
  using namespace hft;
  OrderBook book;
  book.apply({1, EventType::add, Side::buy, parse_price("100.00"), qty_scale, 1});
  book.apply({2, EventType::add, Side::sell, parse_price("100.02"), 2 * qty_scale, 2});
  REQUIRE(book.top().bid->price == parse_price("100.00"));
  REQUIRE(book.top().ask->qty == 2 * qty_scale);
  book.apply({3, EventType::trade, Side::buy, parse_price("100.02"), qty_scale, 3});
  REQUIRE(book.top().ask->qty == qty_scale);

  ExecutionSimulator exec({100, 1.0, 0.0, qty_scale});
  auto fills = exec.execute({10, Side::buy, parse_price("100.02"), qty_scale, 7}, book);
  REQUIRE(fills.size() == 1);
  REQUIRE(fills[0].ts == 110);

  StrategyState state{"test"};
  apply_fill(state, fills[0], parse_price("100.02"));
  REQUIRE(state.inventory == qty_scale);
  REQUIRE(mark_to_market(state, parse_price("100.02")) <= 0);

  const auto binance_path = std::filesystem::exists("data/binance_spot_klines/BTCUSDT-2024-01-01.csv")
                                ? std::filesystem::path{"data/binance_spot_klines/BTCUSDT-2024-01-01.csv"}
                                : std::filesystem::path{"../data/binance_spot_klines/BTCUSDT-2024-01-01.csv"};
  const auto binance = load_events(binance_path);
  REQUIRE(binance.size() >= 1000);
  REQUIRE(binance.front().ts == 1704067200000);
  REQUIRE(binance.front().price > parse_price("40000.00"));
  REQUIRE(std::is_sorted(binance.begin(), binance.end(), [](const auto &lhs, const auto &rhs) {
    if (lhs.ts != rhs.ts) return lhs.ts < rhs.ts;
    return lhs.order_id < rhs.order_id;
  }));

  const auto synthetic_path = std::filesystem::exists("data/synthetic/events.csv")
                                  ? std::filesystem::path{"data/synthetic/events.csv"}
                                  : std::filesystem::path{"../data/synthetic/events.csv"};
  const auto synthetic_fixture = load_events(synthetic_path);
  REQUIRE(synthetic_fixture.size() >= 1000);
  REQUIRE(std::is_sorted(synthetic_fixture.begin(), synthetic_fixture.end(), [](const auto &lhs, const auto &rhs) {
    if (lhs.ts != rhs.ts) return lhs.ts < rhs.ts;
    return lhs.order_id < rhs.order_id;
  }));

  const auto events = synthetic_events(50);
  const auto a = replay(events, {MarketMakingStrategy{}, ImbalanceStrategy{}}, ExecutionConfig{});
  const auto b = replay(events, {MarketMakingStrategy{}, ImbalanceStrategy{}}, ExecutionConfig{});
  REQUIRE(a.strategies.size() == b.strategies.size());
  REQUIRE(a.strategies[0].fills.size() == b.strategies[0].fills.size());
  REQUIRE(!benchmark(a).empty());
  REQUIRE(metrics_json(a, benchmark(a)).find("events_per_sec") != std::string::npos);
  return 0;
}
