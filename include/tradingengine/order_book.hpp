#pragma once

#include <unordered_map>

#include "tradingengine/book_side.hpp"
#include "tradingengine/order.hpp"

namespace tradingengine {

class OrderBook {
 public:
  explicit OrderBook(Symbol symbol);

  MatchResult submit_order(const NewOrderRequest& request, Sequence sequence);
  MatchResult cancel_order(const CancelOrderRequest& request);
  MatchResult modify_order(const ModifyOrderRequest& request, Sequence sequence);

  Price best_bid();
  Price best_ask();
  const Symbol& symbol() const { return symbol_; }

  std::size_t open_order_count() const { return orders_.size(); }
  Quantity open_quantity(OrderId order_id) const;
  bool has_order(OrderId order_id) const;

 private:
  struct OrderRecord {
    OrderId order_id = 0;
    Side side = Side::Buy;
    OrderType type = OrderType::Limit;
    TimeInForce tif = TimeInForce::GTC;
    Price price = kInvalidPrice;
    Quantity original_quantity = 0;
    Quantity remaining_quantity = 0;
    Quantity cumulative_quantity = 0;
    Sequence arrival_sequence = 0;
  };

  bool validate_new_order(const NewOrderRequest& request,
                          ExecutionReport& rejection);
  bool can_fully_fill(const OrderRecord& incoming) const;
  bool crosses(const OrderRecord& incoming, Price best_opposite_price) const;
  TimeInForce effective_tif(const OrderRecord& incoming) const;
  OrderStatus status_for_remaining(Quantity remaining) const;
  OrderId next_live_order_id(PriceLevel& level);
  Sequence next_exec_id();

  ExecutionReport make_report(ExecType type, OrderStatus status,
                              OrderId order_id, Quantity cumulative_quantity,
                              Quantity remaining, Quantity last_quantity,
                              Price price, Price last_price,
                              OrderId match_order_id, const std::string& text);

  MatchResult match_order(OrderRecord& incoming);
  BookSide& side_for(Side side);
  BookSide& opposite_for(Side side);
  const BookSide& side_for(Side side) const;
  const BookSide& opposite_for(Side side) const;

  Symbol symbol_;
  std::unordered_map<OrderId, OrderRecord> orders_;
  BookSide bids_;
  BookSide asks_;
  Sequence next_exec_id_;
};

}  // namespace tradingengine
