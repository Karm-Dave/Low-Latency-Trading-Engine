#include "tradingengine/book_side.hpp"

namespace tradingengine {

BookSide::BookSide(Side side)
    : side_(side), price_heap_(PriceComparator{side == Side::Buy}) {
  levels_.reserve(1u << 12);
}

bool BookSide::PriceComparator::operator()(Price lhs, Price rhs) const {
  return bid_side ? (lhs < rhs) : (lhs > rhs);
}

void BookSide::add_order(OrderId order_id, Price price, Quantity quantity) {
  if (quantity == 0 || price == kInvalidPrice) {
    return;
  }

  auto level_it = levels_.find(price);
  if (level_it == levels_.end()) {
    PriceLevel level;
    level.price = price;
    level.total_quantity = quantity;
    level.fifo.push_back(order_id);
    levels_.emplace(price, level);
    price_heap_.push(price);
    return;
  }

  level_it->second.total_quantity += quantity;
  level_it->second.fifo.push_back(order_id);
}

void BookSide::reduce_quantity(Price price, Quantity quantity) {
  auto level_it = levels_.find(price);
  if (level_it == levels_.end()) {
    return;
  }

  PriceLevel& level = level_it->second;
  if (quantity >= level.total_quantity) {
    level.total_quantity = 0;
    return;
  }
  level.total_quantity -= quantity;
}

PriceLevel* BookSide::find_level(Price price) {
  auto it = levels_.find(price);
  if (it == levels_.end()) {
    return nullptr;
  }
  return &it->second;
}

const PriceLevel* BookSide::find_level(Price price) const {
  auto it = levels_.find(price);
  if (it == levels_.end()) {
    return nullptr;
  }
  return &it->second;
}

void BookSide::cleanup_top() {
  while (!price_heap_.empty()) {
    const Price top = price_heap_.top();
    auto it = levels_.find(top);
    if (it == levels_.end()) {
      price_heap_.pop();
      continue;
    }
    if (it->second.total_quantity == 0) {
      levels_.erase(it);
      price_heap_.pop();
      continue;
    }
    break;
  }
}

Price BookSide::best_price() {
  cleanup_top();
  return price_heap_.empty() ? kInvalidPrice : price_heap_.top();
}

std::vector<Price> BookSide::price_ladder() const {
  std::priority_queue<Price, std::vector<Price>, PriceComparator> heap = price_heap_;
  std::vector<Price> ladder;
  ladder.reserve(heap.size());

  while (!heap.empty()) {
    const Price price = heap.top();
    heap.pop();
    auto it = levels_.find(price);
    if (it == levels_.end() || it->second.total_quantity == 0) {
      continue;
    }
    ladder.push_back(price);
  }
  return ladder;
}

bool BookSide::empty() { return best_price() == kInvalidPrice; }

}  // namespace tradingengine
