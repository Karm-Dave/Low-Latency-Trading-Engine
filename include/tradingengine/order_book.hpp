#pragma once

#include <unordered_map>

#include "tradingengine/book_side.hpp"
#include "tradingengine/order.hpp"

namespace tradingengine {

class OrderBook {
 public:
  OrderBook();

  MatchResult submit_order(const NewOrderRequest& request, Sequence sequence);
  MatchResult cancel_order(const CancelOrderRequest& request);
  MatchResult modify_order(const ModifyOrderRequest& request, Sequence sequence);

  Price best_bid();
  Price best_ask();

  std::size_t open_order_count() const { return orders_.size(); }
  Quantity open_quantity(OrderId order_id) const;
  bool has_order(OrderId order_id) const;

 private:
  struct OrderRecord {
    OrderId order_id = 0;
    Symbol symbol;
    Side side = Side::Buy;
    OrderType type = OrderType::Limit;
    Price price = kInvalidPrice;
    Quantity original_quantity = 0;
    Quantity remaining_quantity = 0;
    Sequence arrival_sequence = 0;
  };

  bool validate_new_order(const NewOrderRequest& request,
                          ExecutionReport& rejection) const;
  bool crosses(const OrderRecord& incoming, Price best_opposite_price) const;
  OrderId next_live_order_id(PriceLevel& level);

  ExecutionReport make_report(ExecType type, const Symbol& symbol,
                              OrderId order_id, Quantity remaining,
                              Quantity last_quantity, Price price,
                              Price last_price, OrderId match_order_id,
                              const std::string& text) const;

  MatchResult match_order(OrderRecord& incoming);
  BookSide& side_for(Side side);
  BookSide& opposite_for(Side side);
  const BookSide& side_for(Side side) const;

  std::unordered_map<OrderId, OrderRecord> orders_;
  BookSide bids_;
  BookSide asks_;
};

}  // namespace tradingengine

