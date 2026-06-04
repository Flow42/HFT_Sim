#include "hft/order_book.hpp"

#include <algorithm>

namespace hft {

Price BookTop::mid() const {
  if (!bid || !ask) return 0;
  return (bid->price + ask->price) / 2;
}

Price BookTop::spread() const {
  if (!bid || !ask) return 0;
  return ask->price - bid->price;
}

void OrderBook::add_level(Side side, Price price, Qty qty) {
  if (qty <= 0) return;
  auto &book = side == Side::buy ? bids_[price] : asks_[price];
  book += qty;
}

void OrderBook::remove_level(Side side, Price price, Qty qty) {
  if (qty <= 0) return;
  if (side == Side::buy) {
    auto it = bids_.find(price);
    if (it == bids_.end()) return;
    it->second -= std::min(qty, it->second);
    if (it->second <= 0) bids_.erase(it);
  } else {
    auto it = asks_.find(price);
    if (it == asks_.end()) return;
    it->second -= std::min(qty, it->second);
    if (it->second <= 0) asks_.erase(it);
  }
}

void OrderBook::apply(const MarketEvent &event) {
  if (event.type == EventType::trade) {
    remove_level(opposite(event.side), event.price, event.qty);
    return;
  }
  if (event.type == EventType::cancel || event.type == EventType::modify) {
    if (const auto existing = orders_.find(event.order_id); existing != orders_.end()) {
      remove_level(existing->second.side, existing->second.price, existing->second.qty);
      if (event.type == EventType::cancel || event.qty <= 0) {
        orders_.erase(existing);
        return;
      }
      existing->second = OrderRef{event.side, event.price, event.qty};
      add_level(event.side, event.price, event.qty);
      return;
    }
  }
  if (event.type == EventType::add || event.type == EventType::modify) {
    orders_[event.order_id] = OrderRef{event.side, event.price, event.qty};
    add_level(event.side, event.price, event.qty);
  }
}

BookTop OrderBook::top() const {
  BookTop top;
  if (!bids_.empty()) top.bid = Level{bids_.begin()->first, bids_.begin()->second};
  if (!asks_.empty()) top.ask = Level{asks_.begin()->first, asks_.begin()->second};
  return top;
}

std::vector<Level> OrderBook::bids(std::size_t depth) const {
  std::vector<Level> out;
  out.reserve(depth);
  for (auto it = bids_.begin(); it != bids_.end() && out.size() < depth; ++it) {
    out.push_back(Level{it->first, it->second});
  }
  return out;
}

std::vector<Level> OrderBook::asks(std::size_t depth) const {
  std::vector<Level> out;
  out.reserve(depth);
  for (auto it = asks_.begin(); it != asks_.end() && out.size() < depth; ++it) {
    out.push_back(Level{it->first, it->second});
  }
  return out;
}

Qty OrderBook::depth_qty(Side side, std::size_t levels) const {
  Qty qty{};
  std::size_t seen{};
  if (side == Side::buy) {
    for (const auto &[_, level_qty] : bids_) {
      qty += level_qty;
      if (++seen >= levels) break;
    }
  } else {
    for (const auto &[_, level_qty] : asks_) {
      qty += level_qty;
      if (++seen >= levels) break;
    }
  }
  return qty;
}

bool OrderBook::empty() const { return bids_.empty() && asks_.empty(); }

} // namespace hft
