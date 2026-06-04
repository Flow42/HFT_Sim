#pragma once

#include "hft/types.hpp"

#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

namespace hft {

struct Level {
  Price price{};
  Qty qty{};
};

struct BookTop {
  std::optional<Level> bid;
  std::optional<Level> ask;
  [[nodiscard]] Price mid() const;
  [[nodiscard]] Price spread() const;
};

class OrderBook {
public:
  void apply(const MarketEvent &event);
  [[nodiscard]] BookTop top() const;
  [[nodiscard]] std::vector<Level> bids(std::size_t depth) const;
  [[nodiscard]] std::vector<Level> asks(std::size_t depth) const;
  [[nodiscard]] Qty depth_qty(Side side, std::size_t levels) const;
  [[nodiscard]] bool empty() const;

private:
  struct OrderRef {
    Side side{};
    Price price{};
    Qty qty{};
  };

  void add_level(Side side, Price price, Qty qty);
  void remove_level(Side side, Price price, Qty qty);

  std::map<Price, Qty, std::greater<Price>> bids_;
  std::map<Price, Qty, std::less<Price>> asks_;
  std::unordered_map<std::uint64_t, OrderRef> orders_;
};

} // namespace hft
