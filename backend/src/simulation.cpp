#include "hft/simulation.hpp"

#include "hft/data.hpp"
#include "hft/execution.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <random>
#include <sstream>
#include <unordered_map>

namespace hft {
namespace {

struct AssetRuntime {
  SimAssetConfig config;
  Price mid{};
  double ewma_return{};
  double ewma_abs_return{};
  double volatility{};
  double imbalance{};
  double intensity{};
  Qty bid_qty{};
  Qty ask_qty{};
  Price last_mid{};
};

struct TraderRuntime {
  std::int64_t cash{};
  std::unordered_map<std::string, Qty> inventory;
};

[[nodiscard]] const char *side_text(Side side) {
  return side == Side::buy ? "buy" : "sell";
}

[[nodiscard]] Price clamp_price(Price price) {
  return std::max<Price>(price, 1);
}

[[nodiscard]] std::int64_t notional(Price price, Qty qty) {
  return static_cast<std::int64_t>((price * qty) / qty_scale);
}

[[nodiscard]] std::int64_t fee_for(Price price, Qty qty, double fee_bps) {
  const auto value = static_cast<double>(price) * static_cast<double>(qty) / static_cast<double>(qty_scale);
  return static_cast<std::int64_t>(std::llround(value * fee_bps / 10'000.0));
}

[[nodiscard]] std::int64_t total_equity(const TraderRuntime &trader,
                                        const std::unordered_map<std::string, Price> &marks) {
  auto equity = trader.cash;
  for (const auto &[symbol, inventory] : trader.inventory) {
    const auto mark = marks.find(symbol);
    if (mark == marks.end()) continue;
    equity += static_cast<std::int64_t>((inventory * mark->second) / qty_scale);
  }
  return equity;
}

[[nodiscard]] Qty order_qty_for(const AssetRuntime &asset) {
  const auto visible = std::max<Qty>(qty_scale / 10, std::min(asset.bid_qty, asset.ask_qty));
  return std::max<Qty>(qty_scale / 20, visible / 20);
}

[[nodiscard]] std::vector<OrderIntent> trader_decision(const SimulationConfig &config, const ExchangeState &state,
                                                       const TraderRuntime &trader) {
  const auto inventory = trader.inventory.contains(state.symbol) ? trader.inventory.at(state.symbol) : Qty{};
  const auto qty = std::max<Qty>(qty_scale / 50, std::min(state.bid_qty, state.ask_qty) / 25);
  const auto half_spread = std::max<Price>(5, (state.ask - state.bid) / 2);
  std::vector<OrderIntent> out;
  if (config.strategy == "order_book_imbalance") {
    if (std::abs(state.order_flow_imbalance) < 0.22) return out;
    const auto side = state.order_flow_imbalance > 0.0 ? Side::buy : Side::sell;
    const auto price = side == Side::buy ? state.ask : state.bid;
    out.push_back({state.ts, side, price, qty, 1});
    return out;
  }
  if (config.strategy == "trend_following") {
    if (std::abs(state.signal) < 0.00008) return out;
    const auto side = state.signal > 0.0 ? Side::buy : Side::sell;
    const auto price = side == Side::buy ? state.ask : state.bid;
    out.push_back({state.ts, side, price, qty, 3});
    return out;
  }
  const auto skew = static_cast<Price>(std::llround(static_cast<double>(inventory) / static_cast<double>(qty_scale) * 2.0));
  out.push_back({state.ts, Side::buy, clamp_price(state.mid - half_spread - skew), qty, 1});
  out.push_back({state.ts, Side::sell, clamp_price(state.mid + half_spread - skew), qty, 1});
  return out;
}

[[nodiscard]] bool can_submit(const SimulationConfig &config, const TraderRuntime &trader, const std::string &symbol,
                              const OrderIntent &order) {
  const auto current_inventory = trader.inventory.contains(symbol) ? trader.inventory.at(symbol) : Qty{};
  const auto next_inventory = order.side == Side::buy ? current_inventory + order.qty : current_inventory - order.qty;
  const auto abs_inventory = next_inventory < 0 ? -next_inventory : next_inventory;
  if (config.trader.max_position > 0 && abs_inventory > config.trader.max_position) return false;
  if (order.side == Side::buy) return trader.cash >= notional(order.price, order.qty) + fee_for(order.price, order.qty, config.fee_bps);
  if (!config.trader.allow_short && current_inventory < order.qty) return false;
  return true;
}

[[nodiscard]] bool fills_against_other_flow(const OrderIntent &order, const ExchangeState &state,
                                            std::mt19937_64 &rng) {
  const auto pressure = order.side == Side::buy ? std::max(0.0, -state.order_flow_imbalance)
                                                : std::max(0.0, state.order_flow_imbalance);
  const auto near_top = order.side == Side::buy ? static_cast<double>(order.price >= state.bid)
                                                : static_cast<double>(order.price <= state.ask);
  const auto probability = std::clamp(0.05 + 0.35 * pressure + 0.20 * near_top + 0.08 * state.trade_intensity,
                                      0.01, 0.92);
  return std::bernoulli_distribution(probability)(rng);
}

void apply_trader_fill(TraderRuntime &trader, TraderEvent &event, double fee_bps,
                       const std::unordered_map<std::string, Price> &marks,
                       std::int64_t starting_cash) {
  const auto fee = fee_for(event.price, event.qty, fee_bps);
  const auto value = notional(event.price, event.qty);
  auto &inventory = trader.inventory[event.symbol];
  if (event.side == Side::buy) {
    trader.cash -= value + fee;
    inventory += event.qty;
  } else {
    trader.cash += value - fee;
    inventory -= event.qty;
  }
  event.fee = fee;
  event.inventory = inventory;
  event.cash = trader.cash;
  event.equity = total_equity(trader, marks);
  event.pnl = event.equity - starting_cash;
}

[[nodiscard]] std::vector<AssetRuntime> initialize_assets(const SimulationConfig &config) {
  std::vector<AssetRuntime> assets;
  assets.reserve(config.assets.size());
  for (const auto &asset : config.assets) {
    const auto price = asset.initial_price > 0 ? asset.initial_price : parse_price("100.00");
    assets.push_back(AssetRuntime{asset, price, 0.0, 0.0, 0.0, 0.0, 0.2, 5 * qty_scale, 5 * qty_scale, price});
  }
  return assets;
}

} // namespace

SimulationResult run_simulation(SimulationConfig config) {
  if (config.assets.empty()) config.assets.push_back({"BTCUSDT", parse_price("42283.58")});
  config.samples = std::max<std::size_t>(config.samples, 1'000);

  auto assets = initialize_assets(config);
  std::mt19937_64 rng(config.seed);
  std::normal_distribution<double> normal(0.0, 1.0);
  std::student_t_distribution<double> tails(4.0);
  std::uniform_real_distribution<double> uniform(0.0, 1.0);

  TraderRuntime trader{config.trader.starting_cash, {}};
  SimulationResult result;
  result.config = config;
  result.states.reserve(config.samples * assets.size());
  result.trader_events.reserve(config.samples * assets.size());
  std::unordered_map<std::string, Price> marks;

  for (std::size_t sample = 0; sample < config.samples; ++sample) {
    const auto ts = static_cast<TimestampNs>(sample * 1'000'000);
    for (auto &asset : assets) {
      const auto cluster = 0.75 * asset.volatility + 0.25 * std::abs(tails(rng)) * 0.00018;
      const auto informed_flow = std::tanh(asset.ewma_return * 18'000.0 + normal(rng) * 0.65);
      const auto noise_flow = normal(rng) * (0.00012 + cluster);
      const auto jump = uniform(rng) < 0.002 ? normal(rng) * 0.006 : 0.0;
      const auto ret = noise_flow + informed_flow * 0.00008 + jump;
      asset.last_mid = asset.mid;
      asset.mid = clamp_price(asset.mid + static_cast<Price>(std::llround(static_cast<double>(asset.mid) * ret)));
      asset.ewma_return = 0.96 * asset.ewma_return + 0.04 * ret;
      asset.ewma_abs_return = 0.97 * asset.ewma_abs_return + 0.03 * std::abs(ret);
      asset.volatility = 0.94 * asset.volatility + 0.06 * cluster;
      asset.imbalance = std::clamp(0.82 * asset.imbalance + 0.18 * informed_flow, -0.98, 0.98);
      asset.intensity = std::clamp(0.12 + std::abs(informed_flow) * 0.55 + asset.volatility * 1'600.0, 0.05, 1.0);
      const auto spread_bps = 1.0 + asset.volatility * 20'000.0 + (1.0 - asset.intensity) * 1.5;
      const auto half_spread = std::max<Price>(4, static_cast<Price>(std::llround(static_cast<double>(asset.mid) * spread_bps / 20'000.0)));
      asset.bid_qty = static_cast<Qty>(std::llround((2.5 + uniform(rng) * 8.0 + (1.0 - std::max(0.0, asset.imbalance)) * 4.0) *
                                                    static_cast<double>(qty_scale)));
      asset.ask_qty = static_cast<Qty>(std::llround((2.5 + uniform(rng) * 8.0 + (1.0 + std::min(0.0, asset.imbalance)) * 4.0) *
                                                    static_cast<double>(qty_scale)));

      const ExchangeState state{ts, asset.config.symbol, clamp_price(asset.mid - half_spread),
                                clamp_price(asset.mid + half_spread), asset.mid, asset.bid_qty, asset.ask_qty,
                                asset.ewma_abs_return, asset.imbalance, asset.intensity, asset.ewma_return};
      marks[state.symbol] = state.mid;
      result.states.push_back(state);

      const auto decision_start = std::chrono::steady_clock::now();
      const auto orders = trader_decision(config, state, trader);
      const auto decision_end = std::chrono::steady_clock::now();
      const auto latency = std::chrono::duration_cast<std::chrono::nanoseconds>(decision_end - decision_start).count();

      for (const auto &order : orders) {
        if (!can_submit(config, trader, state.symbol, order)) continue;
        TraderEvent event{state.ts, state.symbol, config.strategy, order.side, order.price,
                          std::min(order.qty, order_qty_for(asset)), false, 0,
                          trader.inventory[state.symbol], trader.cash, total_equity(trader, marks),
                          total_equity(trader, marks) - config.trader.starting_cash, latency};
        if (fills_against_other_flow(order, state, rng)) {
          event.filled = true;
          apply_trader_fill(trader, event, config.fee_bps, marks, config.trader.starting_cash);
        }
        result.trader_events.push_back(event);
      }
    }
  }
  result.json = simulation_json(result);
  return result;
}

std::string simulation_json(const SimulationResult &result) {
  std::ostringstream out;
  out << "{\"type\":\"simulation\",\"config\":{\"seed\":" << result.config.seed
      << ",\"samples\":" << result.config.samples
      << ",\"strategy\":\"" << result.config.strategy
      << "\",\"fee_bps\":" << result.config.fee_bps
      << ",\"trader\":{\"name\":\"" << result.config.trader.name
      << "\",\"starting_cash\":" << to_double_price(result.config.trader.starting_cash) << "}},";
  out << "\"states\":[";
  for (std::size_t i = 0; i < result.states.size(); ++i) {
    if (i != 0) out << ',';
    const auto &s = result.states[i];
    out << "{\"ts\":" << s.ts << ",\"symbol\":\"" << s.symbol
        << "\",\"bid\":" << to_double_price(s.bid)
        << ",\"ask\":" << to_double_price(s.ask)
        << ",\"mid\":" << to_double_price(s.mid)
        << ",\"bid_qty\":" << to_double_qty(s.bid_qty)
        << ",\"ask_qty\":" << to_double_qty(s.ask_qty)
        << ",\"volatility\":" << s.volatility
        << ",\"order_flow_imbalance\":" << s.order_flow_imbalance
        << ",\"trade_intensity\":" << s.trade_intensity
        << ",\"signal\":" << s.signal << '}';
  }
  out << "],\"trader_events\":[";
  for (std::size_t i = 0; i < result.trader_events.size(); ++i) {
    if (i != 0) out << ',';
    const auto &e = result.trader_events[i];
    out << "{\"ts\":" << e.ts << ",\"symbol\":\"" << e.symbol
        << "\",\"strategy\":\"" << e.strategy << "\",\"side\":\"" << side_text(e.side)
        << "\",\"price\":" << to_double_price(e.price)
        << ",\"qty\":" << to_double_qty(e.qty)
        << ",\"filled\":" << (e.filled ? "true" : "false")
        << ",\"fee\":" << to_double_price(e.fee)
        << ",\"inventory\":" << to_double_qty(e.inventory)
        << ",\"cash\":" << to_double_price(e.cash)
        << ",\"equity\":" << to_double_price(e.equity)
        << ",\"pnl\":" << to_double_price(e.pnl)
        << ",\"latency_ns\":" << e.latency_ns << '}';
  }
  out << "]}";
  return out.str();
}

void write_trader_events_csv(const std::filesystem::path &path, const std::vector<TraderEvent> &events) {
  std::ofstream out(path);
  out << "ts,symbol,strategy,side,price,qty,filled,fee,inventory,cash,equity,pnl,latency_ns\n";
  for (const auto &e : events) {
    out << e.ts << ',' << e.symbol << ',' << e.strategy << ',' << side_text(e.side) << ','
        << fmt_price(e.price) << ',' << fmt_qty(e.qty) << ',' << (e.filled ? 1 : 0) << ','
        << fmt_price(e.fee) << ',' << fmt_qty(e.inventory) << ',' << fmt_price(e.cash) << ','
        << fmt_price(e.equity) << ',' << fmt_price(e.pnl) << ',' << e.latency_ns << '\n';
  }
}

} // namespace hft
