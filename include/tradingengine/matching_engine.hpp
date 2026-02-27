#pragma once

#include <atomic>
#include <cstddef>
#include <unordered_map>

#include "tradingengine/order_book.hpp"

namespace tradingengine {

class MatchingEngine {
 public:
  MatchingEngine();

  MatchResult submit_order(const NewOrderRequest& request);
  MatchResult cancel_order(const CancelOrderRequest& request);
  MatchResult modify_order(const ModifyOrderRequest& request);

  Price best_bid(const Symbol& symbol);
  Price best_ask(const Symbol& symbol);
  std::size_t open_order_count(const Symbol& symbol) const;
  Quantity open_quantity(const Symbol& symbol, OrderId order_id) const;
  bool has_order(const Symbol& symbol, OrderId order_id) const;

 private:
  Sequence next_sequence();
  OrderBook& get_or_create_book(const Symbol& symbol);
  const OrderBook* find_book(const Symbol& symbol) const;

  std::unordered_map<Symbol, OrderBook> books_;
  std::atomic<Sequence> sequence_;
};

}  // namespace tradingengine
