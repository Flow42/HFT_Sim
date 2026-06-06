#include "hft/ws_server.hpp"

#include "hft/data.hpp"
#include "hft/replay.hpp"
#include "hft/simulation.hpp"

#include <arpa/inet.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <cctype>
#include <filesystem>
#include <iostream>
#include <netinet/in.h>
#include <optional>
#include <sstream>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace hft {
namespace {

[[nodiscard]] std::uint32_t rol(std::uint32_t value, int bits) {
  return (value << bits) | (value >> (32 - bits));
}

[[nodiscard]] std::array<std::uint8_t, 20> sha1(std::string_view input) {
  std::vector<std::uint8_t> data(input.begin(), input.end());
  const auto bit_len = static_cast<std::uint64_t>(data.size()) * 8U;
  data.push_back(0x80);
  while ((data.size() % 64) != 56) data.push_back(0);
  for (int i = 7; i >= 0; --i) data.push_back(static_cast<std::uint8_t>((bit_len >> (i * 8)) & 0xffU));
  std::uint32_t h0 = 0x67452301U;
  std::uint32_t h1 = 0xefcdab89U;
  std::uint32_t h2 = 0x98badcfeU;
  std::uint32_t h3 = 0x10325476U;
  std::uint32_t h4 = 0xc3d2e1f0U;
  for (std::size_t chunk = 0; chunk < data.size(); chunk += 64) {
    std::array<std::uint32_t, 80> w{};
    for (int i = 0; i < 16; ++i) {
      const auto j = chunk + static_cast<std::size_t>(i * 4);
      w[static_cast<std::size_t>(i)] = (static_cast<std::uint32_t>(data[j]) << 24U) |
                                       (static_cast<std::uint32_t>(data[j + 1]) << 16U) |
                                       (static_cast<std::uint32_t>(data[j + 2]) << 8U) |
                                       static_cast<std::uint32_t>(data[j + 3]);
    }
    for (int i = 16; i < 80; ++i) w[static_cast<std::size_t>(i)] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    auto a = h0;
    auto b = h1;
    auto c = h2;
    auto d = h3;
    auto e = h4;
    for (int i = 0; i < 80; ++i) {
      std::uint32_t f{};
      std::uint32_t k{};
      if (i < 20) {
        f = (b & c) | ((~b) & d);
        k = 0x5a827999U;
      } else if (i < 40) {
        f = b ^ c ^ d;
        k = 0x6ed9eba1U;
      } else if (i < 60) {
        f = (b & c) | (b & d) | (c & d);
        k = 0x8f1bbcdcU;
      } else {
        f = b ^ c ^ d;
        k = 0xca62c1d6U;
      }
      const auto temp = rol(a, 5) + f + e + k + w[static_cast<std::size_t>(i)];
      e = d;
      d = c;
      c = rol(b, 30);
      b = a;
      a = temp;
    }
    h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
  }
  std::array<std::uint8_t, 20> digest{};
  const std::array words{h0, h1, h2, h3, h4};
  for (std::size_t i = 0; i < words.size(); ++i) {
    digest[i * 4] = static_cast<std::uint8_t>((words[i] >> 24U) & 0xffU);
    digest[i * 4 + 1] = static_cast<std::uint8_t>((words[i] >> 16U) & 0xffU);
    digest[i * 4 + 2] = static_cast<std::uint8_t>((words[i] >> 8U) & 0xffU);
    digest[i * 4 + 3] = static_cast<std::uint8_t>(words[i] & 0xffU);
  }
  return digest;
}

[[nodiscard]] std::string base64(const std::array<std::uint8_t, 20> &bytes) {
  static constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for (std::size_t i = 0; i < bytes.size(); i += 3) {
    const std::uint32_t b0 = bytes[i];
    const std::uint32_t b1 = i + 1 < bytes.size() ? bytes[i + 1] : 0;
    const std::uint32_t b2 = i + 2 < bytes.size() ? bytes[i + 2] : 0;
    const auto triple = (b0 << 16U) | (b1 << 8U) | b2;
    out.push_back(alphabet[(triple >> 18U) & 0x3fU]);
    out.push_back(alphabet[(triple >> 12U) & 0x3fU]);
    out.push_back(i + 1 < bytes.size() ? alphabet[(triple >> 6U) & 0x3fU] : '=');
    out.push_back(i + 2 < bytes.size() ? alphabet[triple & 0x3fU] : '=');
  }
  return out;
}

[[nodiscard]] std::string lowercase(std::string text) {
  for (auto &ch : text) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return text;
}

[[nodiscard]] std::string header_value(std::string_view request, std::string_view name) {
  const auto lower_request = lowercase(std::string(request));
  const auto lower_name = lowercase(std::string(name));
  const auto at = lower_request.find(lower_name);
  if (at == std::string_view::npos) return {};
  const auto colon = lower_request.find(':', at);
  const auto end = lower_request.find("\r\n", colon);
  auto value = request.substr(colon + 1, end - colon - 1);
  while (!value.empty() && value.front() == ' ') value.remove_prefix(1);
  return std::string(value);
}

[[nodiscard]] std::string request_target(std::string_view request) {
  const auto first_space = request.find(' ');
  if (first_space == std::string_view::npos) return "/";
  const auto second_space = request.find(' ', first_space + 1);
  if (second_space == std::string_view::npos) return "/";
  return std::string(request.substr(first_space + 1, second_space - first_space - 1));
}

[[nodiscard]] std::string query_value(std::string_view target, std::string_view name) {
  const auto question = target.find('?');
  if (question == std::string_view::npos) return {};
  auto query = target.substr(question + 1);
  const std::string needle = std::string(name) + "=";
  while (!query.empty()) {
    const auto amp = query.find('&');
    const auto pair = query.substr(0, amp);
    if (pair.starts_with(needle)) return std::string(pair.substr(needle.size()));
    if (amp == std::string_view::npos) break;
    query.remove_prefix(amp + 1);
  }
  return {};
}

[[nodiscard]] std::optional<TimestampNs> query_timestamp(std::string_view target, std::string_view name) {
  const auto value = query_value(target, name);
  if (value.empty()) return std::nullopt;
  try {
    return static_cast<TimestampNs>(std::stoll(value));
  } catch (...) {
    return std::nullopt;
  }
}

[[nodiscard]] std::optional<Price> query_price(std::string_view target, std::string_view name) {
  const auto value = query_value(target, name);
  if (value.empty()) return std::nullopt;
  try {
    const auto parsed = parse_price(value);
    return parsed > 0 ? std::optional<Price>{parsed} : std::nullopt;
  } catch (...) {
    return std::nullopt;
  }
}

[[nodiscard]] std::optional<std::uint64_t> query_u64(std::string_view target, std::string_view name) {
  const auto value = query_value(target, name);
  if (value.empty()) return std::nullopt;
  try {
    return static_cast<std::uint64_t>(std::stoull(value));
  } catch (...) {
    return std::nullopt;
  }
}

[[nodiscard]] std::optional<double> query_double(std::string_view target, std::string_view name) {
  const auto value = query_value(target, name);
  if (value.empty()) return std::nullopt;
  try {
    return std::stod(value);
  } catch (...) {
    return std::nullopt;
  }
}

[[nodiscard]] std::vector<std::string> split_list(std::string_view text) {
  std::vector<std::string> out;
  while (!text.empty()) {
    const auto comma = text.find(',');
    const auto item = text.substr(0, comma);
    if (!item.empty()) out.emplace_back(item);
    if (comma == std::string_view::npos) break;
    text.remove_prefix(comma + 1);
  }
  return out;
}

[[nodiscard]] std::filesystem::path binance_pair_path(std::string_view pair) {
  if (pair == "ETHUSDT") return "data/binance_spot_klines/ETHUSDT-2024-01-01.csv";
  return "data/binance_spot_klines/BTCUSDT-2024-01-01.csv";
}

void apply_time_filter(std::vector<MarketEvent> &events, std::optional<TimestampNs> start,
                       std::optional<TimestampNs> end) {
  if (!start && !end) return;
  events.erase(std::remove_if(events.begin(), events.end(), [start, end](const auto &event) {
    return (start && event.ts < *start) || (end && event.ts > *end);
  }), events.end());
}

void sort_events(std::vector<MarketEvent> &events) {
  std::stable_sort(events.begin(), events.end(), [](const auto &lhs, const auto &rhs) {
    if (lhs.ts != rhs.ts) return lhs.ts < rhs.ts;
    return lhs.order_id < rhs.order_id;
  });
}

[[nodiscard]] std::vector<MarketEvent> events_for_dataset(std::string_view dataset,
                                                          std::string_view pair,
                                                          std::optional<TimestampNs> start,
                                                          std::optional<TimestampNs> end,
                                                          const std::filesystem::path &configured_input) {
  std::vector<MarketEvent> events;
  if (dataset == "synthetic-generated") {
    events = synthetic_events();
  } else {
    const auto path = dataset == "synthetic-csv" ? std::filesystem::path{"data/synthetic/events.csv"}
                    : dataset == "binance-spot-klines" ? binance_pair_path(pair)
                    : configured_input;
    events = std::filesystem::exists(path) ? load_events(path) : synthetic_events();
  }
  apply_time_filter(events, start, end);
  sort_events(events);
  return events;
}

[[nodiscard]] std::vector<Strategy> strategies_for_algorithm(std::string_view algorithm) {
  if (algorithm == "market_making") return {MarketMakingStrategy{}};
  if (algorithm == "order_book_imbalance") return {ImbalanceStrategy{}};
  return {MarketMakingStrategy{}, ImbalanceStrategy{}};
}

[[nodiscard]] Price first_price_or(std::filesystem::path path, Price fallback) {
  try {
    const auto events = load_events(path);
    if (!events.empty()) return events.front().price;
  } catch (...) {
  }
  return fallback;
}

[[nodiscard]] std::vector<SimAssetConfig> simulation_assets(std::string_view dataset, std::string_view pair,
                                                           std::string_view requested_assets) {
  auto symbols = split_list(requested_assets);
  if (symbols.empty()) {
    if (dataset == "binance-spot-klines" && pair == "ETHUSDT") symbols.push_back("ETHUSDT");
    else if (dataset == "binance-spot-klines") symbols.push_back("BTCUSDT");
    else symbols.push_back("SIM");
  }

  std::vector<SimAssetConfig> assets;
  assets.reserve(symbols.size());
  for (const auto &symbol : symbols) {
    if (symbol == "ETHUSDT") {
      assets.push_back({symbol, first_price_or(binance_pair_path("ETHUSDT"), parse_price("2281.87"))});
    } else if (symbol == "BTCUSDT") {
      assets.push_back({symbol, first_price_or(binance_pair_path("BTCUSDT"), parse_price("42283.58"))});
    } else {
      assets.push_back({symbol, first_price_or("data/synthetic/events.csv", parse_price("100.00"))});
    }
  }
  return assets;
}

[[nodiscard]] std::string simulation_for_request(std::string_view target) {
  auto dataset = query_value(target, "dataset");
  auto pair = query_value(target, "pair");
  auto algorithm = query_value(target, "strategy");
  if (dataset.empty()) dataset = "synthetic-csv";
  if (pair.empty()) pair = "BTCUSDT";
  if (algorithm.empty() || algorithm == "all") algorithm = "market_making";

  auto config = SimulationConfig{};
  config.seed = query_u64(target, "seed").value_or(config.seed);
  config.samples = static_cast<std::size_t>(query_u64(target, "samples").value_or(config.samples));
  config.samples = std::clamp<std::size_t>(config.samples, 1'000, 25'000);
  config.strategy = algorithm;
  config.fee_bps = query_double(target, "fee_bps").value_or(config.fee_bps);
  config.trader.name = "dashboard_trader";
  config.trader.starting_cash = query_price(target, "budget").value_or(config.trader.starting_cash);
  config.assets = simulation_assets(dataset, pair, query_value(target, "assets"));

  const auto result = run_simulation(std::move(config));
  std::filesystem::create_directories("out");
  write_trader_events_csv("out/trader_events.csv", result.trader_events);
  return result.json;
}

[[nodiscard]] std::string snapshot_for_request(std::string_view request,
                                               const std::filesystem::path &configured_input) {
  const auto target = request_target(request);
  if (query_value(target, "mode") == "simulation") return simulation_for_request(target);
  auto dataset = query_value(target, "dataset");
  auto pair = query_value(target, "pair");
  auto algorithm = query_value(target, "strategy");
  if (dataset.empty()) dataset = "configured";
  if (pair.empty()) pair = "BTCUSDT";
  if (algorithm.empty()) algorithm = "all";
  auto trader = TraderConfig{};
  trader.name = "dashboard_trader";
  trader.starting_cash = query_price(target, "budget").value_or(trader.starting_cash);
  const auto result = replay(events_for_dataset(dataset, pair, query_timestamp(target, "start"),
                                                query_timestamp(target, "end"), configured_input),
                             strategies_for_algorithm(algorithm),
                             ExecutionConfig{}, trader);
  return result.telemetry_json;
}

[[nodiscard]] bool send_ws_text(int client, std::string_view text) {
  std::vector<std::uint8_t> frame;
  frame.push_back(0x81);
  if (text.size() < 126) {
    frame.push_back(static_cast<std::uint8_t>(text.size()));
  } else if (text.size() <= 0xffffU) {
    frame.push_back(126);
    frame.push_back(static_cast<std::uint8_t>((text.size() >> 8U) & 0xffU));
    frame.push_back(static_cast<std::uint8_t>(text.size() & 0xffU));
  } else {
    frame.push_back(127);
    for (int shift = 56; shift >= 0; shift -= 8) {
      frame.push_back(static_cast<std::uint8_t>((static_cast<std::uint64_t>(text.size()) >> shift) & 0xffU));
    }
  }
  frame.insert(frame.end(), text.begin(), text.end());
  return ::send(client, frame.data(), frame.size(), MSG_NOSIGNAL) == static_cast<ssize_t>(frame.size());
}

void handle_client(int client, const std::filesystem::path &configured_input) {
  char buffer[2048]{};
  recv(client, buffer, sizeof(buffer) - 1, 0);
  const std::string request(buffer);
  const auto key = header_value(request, "Sec-WebSocket-Key");
  if (!key.empty()) {
    const auto accept_key = base64(sha1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"));
    std::ostringstream response;
    response << "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
             << "Sec-WebSocket-Accept: " << accept_key << "\r\n\r\n";
    const auto text = response.str();
    ::send(client, text.data(), text.size(), MSG_NOSIGNAL);
    const auto snapshot = snapshot_for_request(request, configured_input);
    while (send_ws_text(client, snapshot)) {
      std::this_thread::sleep_for(std::chrono::seconds(1));
      char probe{};
      const auto received = recv(client, &probe, sizeof(probe), MSG_DONTWAIT);
      if (received == 0 || received > 0) break;
    }
  }
  close(client);
}

} // namespace

int serve_ws(std::uint16_t port, std::filesystem::path configured_input) {
  const int server = ::socket(AF_INET, SOCK_STREAM, 0);
  if (server < 0) {
    std::cerr << "socket failed\n";
    return 1;
  }
  int opt = 1;
  setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = INADDR_ANY;
  address.sin_port = htons(port);
  if (bind(server, reinterpret_cast<sockaddr *>(&address), sizeof(address)) < 0 || listen(server, 16) < 0) {
    std::cerr << "bind/listen failed on " << port << '\n';
    return 1;
  }
  std::cout << "telemetry WebSocket listening on ws://0.0.0.0:" << port << '\n';
  for (;;) {
    const int client = accept(server, nullptr, nullptr);
    if (client < 0) continue;
    std::thread([client, configured_input] { handle_client(client, configured_input); }).detach();
  }
}

} // namespace hft
