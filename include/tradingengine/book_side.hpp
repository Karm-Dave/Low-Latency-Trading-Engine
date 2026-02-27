#pragma once

#include <deque>
#include <queue>
#include <unordered_map>
#include <vector>

#include "tradingengine/types.hpp"

namespace tradingengine {

struct PriceLevel {
  Price price = kInvalidPrice;
  Quantity total_quantity = 0;
  std::deque<OrderId> fifo;
};

class BookSide {
 public:
  explicit BookSide(Side side);

  Side side() const { return side_; }
  void add_order(OrderId order_id, Price price, Quantity quantity);
  void reduce_quantity(Price price, Quantity quantity);
  Price best_price();
  std::vector<Price> price_ladder() const;
  PriceLevel* find_level(Price price);
  const PriceLevel* find_level(Price price) const;
  bool empty();

 private:
  struct PriceComparator {
    bool bid_side = true;
    bool operator()(Price lhs, Price rhs) const;
  };

  void cleanup_top();

  Side side_;
  std::unordered_map<Price, PriceLevel> levels_;
  std::priority_queue<Price, std::vector<Price>, PriceComparator> price_heap_;
};

}  // namespace tradingengine
