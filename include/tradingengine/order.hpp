#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "tradingengine/types.hpp"

namespace tradingengine {

struct NewOrderRequest {
  OrderId order_id = 0;
  Symbol symbol;
  Side side = Side::Buy;
  OrderType type = OrderType::Limit;
  Price price = kInvalidPrice;
  Quantity quantity = 0;
  TimeInForce tif = TimeInForce::GTC;
};

struct CancelOrderRequest {
  Symbol symbol;
  OrderId order_id = 0;
};

struct ModifyOrderRequest {
  Symbol symbol;
  OrderId order_id = 0;
  Price new_price = kInvalidPrice;
  Quantity new_quantity = 0;
};

struct Trade {
  Symbol symbol;
  OrderId maker_order_id = 0;
  OrderId taker_order_id = 0;
  Side aggressor_side = Side::Buy;
  Price price = kInvalidPrice;
  Quantity quantity = 0;
};

struct ExecutionReport {
  ExecType type = ExecType::Rejected;
  OrderStatus status = OrderStatus::Rejected;
  Symbol symbol;
  OrderId order_id = 0;
  Sequence sequence = 0;
  Sequence exec_id = 0;
  Quantity cumulative_quantity = 0;
  Quantity remaining = 0;
  Quantity last_quantity = 0;
  Price price = kInvalidPrice;
  Price last_price = kInvalidPrice;
  OrderId match_order_id = 0;
  std::string text;
};

struct MatchResult {
  std::vector<ExecutionReport> reports;
  std::vector<Trade> trades;

  void append(MatchResult&& other) {
    reports.insert(reports.end(),
                   std::make_move_iterator(other.reports.begin()),
                   std::make_move_iterator(other.reports.end()));
    trades.insert(trades.end(), std::make_move_iterator(other.trades.begin()),
                  std::make_move_iterator(other.trades.end()));
  }

  std::size_t total_events() const { return reports.size() + trades.size(); }
};

}  // namespace tradingengine
