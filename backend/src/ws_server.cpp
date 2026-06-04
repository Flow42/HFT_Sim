#include "hft/ws_server.hpp"

#include <arpa/inet.h>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <cctype>
#include <iostream>
#include <netinet/in.h>
#include <sstream>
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

void send_ws_text(int client, std::string_view text) {
  std::vector<std::uint8_t> frame;
  frame.push_back(0x81);
  if (text.size() < 126) {
    frame.push_back(static_cast<std::uint8_t>(text.size()));
  } else {
    frame.push_back(126);
    frame.push_back(static_cast<std::uint8_t>((text.size() >> 8U) & 0xffU));
    frame.push_back(static_cast<std::uint8_t>(text.size() & 0xffU));
  }
  frame.insert(frame.end(), text.begin(), text.end());
  ::send(client, frame.data(), frame.size(), 0);
}

} // namespace

int serve_ws(std::uint16_t port, ReplayResult result) {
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
      ::send(client, text.data(), text.size(), 0);
      send_ws_text(client, result.telemetry_json);
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
      const std::array<std::uint8_t, 2> close_frame{0x88, 0x00};
      ::send(client, close_frame.data(), close_frame.size(), 0);
    }
    close(client);
  }
}

} // namespace hft
