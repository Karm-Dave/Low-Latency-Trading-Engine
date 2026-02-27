#include "tradingengine/matching_engine.hpp"

namespace tradingengine {

MatchingEngine::MatchingEngine() : sequence_(1) {}

Sequence MatchingEngine::next_sequence() { return sequence_.fetch_add(1); }

OrderBook& MatchingEngine::get_or_create_book(const Symbol& symbol) {
  auto it = books_.find(symbol);
  if (it != books_.end()) {
    return it->second;
  }
  auto inserted = books_.emplace(symbol, OrderBook(symbol));
  return inserted.first->second;
}

const OrderBook* MatchingEngine::find_book(const Symbol& symbol) const {
  auto it = books_.find(symbol);
  if (it == books_.end()) {
    return nullptr;
  }
  return &it->second;
}

MatchResult MatchingEngine::submit_order(const NewOrderRequest& request) {
  if (request.symbol.empty()) {
    MatchResult result;
    ExecutionReport report;
    report.type = ExecType::Rejected;
    report.status = OrderStatus::Rejected;
    report.order_id = request.order_id;
    report.text = "symbol is required";
    result.reports.push_back(report);
    return result;
  }
  OrderBook& book = get_or_create_book(request.symbol);
  return book.submit_order(request, next_sequence());
}

MatchResult MatchingEngine::cancel_order(const CancelOrderRequest& request) {
  const Symbol symbol = request.symbol;
  auto it = books_.find(symbol);
  if (it == books_.end()) {
    MatchResult result;
    ExecutionReport report;
    report.type = ExecType::Rejected;
    report.symbol = request.symbol;
    report.order_id = request.order_id;
    report.text = "symbol book not found";
    result.reports.push_back(report);
    return result;
  }
  return it->second.cancel_order(request);
}

MatchResult MatchingEngine::modify_order(const ModifyOrderRequest& request) {
  const Symbol symbol = request.symbol;
  auto it = books_.find(symbol);
  if (it == books_.end()) {
    MatchResult result;
    ExecutionReport report;
    report.type = ExecType::Rejected;
    report.symbol = request.symbol;
    report.order_id = request.order_id;
    report.text = "symbol book not found";
    result.reports.push_back(report);
    return result;
  }
  return it->second.modify_order(request, next_sequence());
}

Price MatchingEngine::best_bid(const Symbol& symbol) {
  auto it = books_.find(symbol);
  if (it == books_.end()) {
    return kInvalidPrice;
  }
  return it->second.best_bid();
}

Price MatchingEngine::best_ask(const Symbol& symbol) {
  auto it = books_.find(symbol);
  if (it == books_.end()) {
    return kInvalidPrice;
  }
  return it->second.best_ask();
}

std::size_t MatchingEngine::open_order_count(const Symbol& symbol) const {
  const OrderBook* book = find_book(symbol);
  if (book == nullptr) {
    return 0;
  }
  return book->open_order_count();
}

Quantity MatchingEngine::open_quantity(const Symbol& symbol, OrderId order_id) const {
  const OrderBook* book = find_book(symbol);
  if (book == nullptr) {
    return 0;
  }
  return book->open_quantity(order_id);
}

bool MatchingEngine::has_order(const Symbol& symbol, OrderId order_id) const {
  const OrderBook* book = find_book(symbol);
  if (book == nullptr) {
    return false;
  }
  return book->has_order(order_id);
}

}  // namespace tradingengine
