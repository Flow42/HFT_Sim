#include "hft/data.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace hft {
namespace {

[[nodiscard]] std::string trim(std::string value) {
  const auto first = value.find_first_not_of(" \t\r\n\"");
  const auto last = value.find_last_not_of(" \t\r\n\"");
  if (first == std::string::npos) {
    return {};
  }
  return value.substr(first, last - first + 1);
}

[[nodiscard]] std::vector<std::string> split_csv(std::string_view line) {
  std::vector<std::string> out;
  std::string current;
  bool quoted = false;
  for (const char ch : line) {
    if (ch == '"') {
      quoted = !quoted;
    } else if (ch == ',' && !quoted) {
      out.push_back(trim(current));
      current.clear();
    } else {
      current.push_back(ch);
    }
  }
  out.push_back(trim(current));
  return out;
}

template <typename T> [[nodiscard]] T parse_int(std::string_view text) {
  T value{};
  const auto *begin = text.data();
  const auto *end = text.data() + text.size();
  const auto result = std::from_chars(begin, end, value);
  if (result.ec != std::errc{}) {
    throw std::runtime_error("invalid integer: " + std::string(text));
  }
  return value;
}

[[nodiscard]] EventType parse_type(std::string_view text) {
  if (text == "add") return EventType::add;
  if (text == "modify") return EventType::modify;
  if (text == "cancel") return EventType::cancel;
  if (text == "trade") return EventType::trade;
  throw std::runtime_error("invalid event type: " + std::string(text));
}

[[nodiscard]] Side parse_side(std::string_view text) {
  if (text == "buy" || text == "bid") return Side::buy;
  if (text == "sell" || text == "ask") return Side::sell;
  throw std::runtime_error("invalid side: " + std::string(text));
}

[[nodiscard]] const char *to_text(EventType type) {
  switch (type) {
  case EventType::add: return "add";
  case EventType::modify: return "modify";
  case EventType::cancel: return "cancel";
  case EventType::trade: return "trade";
  }
  return "add";
}

[[nodiscard]] const char *to_text(Side side) {
  return side == Side::buy ? "buy" : "sell";
}

[[nodiscard]] MarketEvent parse_csv_row(const std::vector<std::string> &row) {
  if (row.size() < 6) {
    throw std::runtime_error("expected columns ts,type,side,price,qty,order_id");
  }
  return MarketEvent{parse_int<TimestampNs>(row[0]), parse_type(row[1]), parse_side(row[2]),
                     parse_price(row[3]), parse_qty(row[4]), parse_int<std::uint64_t>(row[5])};
}

[[nodiscard]] std::string json_value(std::string_view line, std::string_view key) {
  const std::string needle = "\"" + std::string(key) + "\"";
  const auto k = line.find(needle);
  if (k == std::string_view::npos) return {};
  const auto colon = line.find(':', k + needle.size());
  if (colon == std::string_view::npos) return {};
  auto end = line.find(',', colon + 1);
  if (end == std::string_view::npos) end = line.find('}', colon + 1);
  return trim(std::string(line.substr(colon + 1, end - colon - 1)));
}

} // namespace

double to_double_price(Price price) { return static_cast<double>(price) / static_cast<double>(price_scale); }
double to_double_qty(Qty qty) { return static_cast<double>(qty) / static_cast<double>(qty_scale); }

Price parse_price(std::string_view text) {
  return static_cast<Price>(std::llround(std::stod(std::string(text)) * static_cast<double>(price_scale)));
}

Qty parse_qty(std::string_view text) {
  return static_cast<Qty>(std::llround(std::stod(std::string(text)) * static_cast<double>(qty_scale)));
}

std::string fmt_price(Price price) {
  std::ostringstream out;
  out << std::fixed << std::setprecision(4) << to_double_price(price);
  return out.str();
}

std::string fmt_qty(Qty qty) {
  std::ostringstream out;
  out << std::fixed << std::setprecision(6) << to_double_qty(qty);
  return out.str();
}

std::vector<MarketEvent> load_events(const std::filesystem::path &path) {
  std::ifstream input(path);
  if (!input) {
    throw std::runtime_error("cannot open market data: " + path.string());
  }
  std::vector<MarketEvent> events;
  std::string line;
  const auto ext = path.extension().string();
  if (ext == ".json" || ext == ".jsonl") {
    while (std::getline(input, line)) {
      if (trim(line).empty()) continue;
      events.push_back(MarketEvent{parse_int<TimestampNs>(json_value(line, "ts")),
                                   parse_type(json_value(line, "type")),
                                   parse_side(json_value(line, "side")),
                                   parse_price(json_value(line, "price")),
                                   parse_qty(json_value(line, "qty")),
                                   parse_int<std::uint64_t>(json_value(line, "order_id"))});
    }
  } else {
    bool header = true;
    while (std::getline(input, line)) {
      if (trim(line).empty()) continue;
      if (header && line.find("ts") != std::string::npos) {
        header = false;
        continue;
      }
      header = false;
      events.push_back(parse_csv_row(split_csv(line)));
    }
  }
  std::stable_sort(events.begin(), events.end(), [](const auto &lhs, const auto &rhs) {
    if (lhs.ts != rhs.ts) return lhs.ts < rhs.ts;
    return lhs.order_id < rhs.order_id;
  });
  return events;
}

void write_events_csv(const std::filesystem::path &path, const std::vector<MarketEvent> &events) {
  std::ofstream out(path);
  out << "ts,type,side,price,qty,order_id\n";
  for (const auto &event : events) {
    out << event.ts << ',' << to_text(event.type) << ',' << to_text(event.side) << ','
        << fmt_price(event.price) << ',' << fmt_qty(event.qty) << ',' << event.order_id << '\n';
  }
}

void write_fills_csv(const std::filesystem::path &path, const std::vector<Fill> &fills) {
  std::ofstream out(path);
  out << "ts,strategy_id,side,price,qty,fee\n";
  for (const auto &fill : fills) {
    out << fill.ts << ',' << fill.strategy_id << ',' << to_text(fill.side) << ',' << fmt_price(fill.price)
        << ',' << fmt_qty(fill.qty) << ',' << fill.fee << '\n';
  }
}

void write_metrics_json(const std::filesystem::path &path, std::string_view json) {
  std::ofstream out(path);
  out << json;
}

std::vector<MarketEvent> synthetic_events(std::size_t cycles) {
  std::vector<MarketEvent> events;
  events.reserve(cycles * 8);
  std::uint64_t id = 1;
  Price mid = 1'000'000;
  for (std::size_t i = 0; i < cycles; ++i) {
    const auto ts = static_cast<TimestampNs>(i * 1'000'000);
    const Price drift = static_cast<Price>((static_cast<int>(i % 17) - 8) * 2);
    mid += drift;
    const Qty base = (1 + static_cast<Qty>(i % 5)) * qty_scale;
    events.push_back({ts, EventType::add, Side::buy, mid - 120, base, id++});
    events.push_back({ts + 10, EventType::add, Side::buy, mid - 90, base + qty_scale, id++});
    events.push_back({ts + 20, EventType::add, Side::sell, mid + 90, base + qty_scale, id++});
    events.push_back({ts + 30, EventType::add, Side::sell, mid + 120, base, id++});
    if (i % 4 == 0) events.push_back({ts + 100, EventType::trade, Side::buy, mid + 90, qty_scale / 2, id++});
    if (i % 7 == 0) events.push_back({ts + 130, EventType::trade, Side::sell, mid - 90, qty_scale / 2, id++});
  }
  return events;
}

} // namespace hft
