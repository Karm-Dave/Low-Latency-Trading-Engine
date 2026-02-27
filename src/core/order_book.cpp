#include "tradingengine/order_book.hpp"

#include <algorithm>

namespace tradingengine {

OrderBook::OrderBook() : bids_(Side::Buy), asks_(Side::Sell) {}

BookSide& OrderBook::side_for(Side side) {
  return side == Side::Buy ? bids_ : asks_;
}

const BookSide& OrderBook::side_for(Side side) const {
  return side == Side::Buy ? bids_ : asks_;
}

BookSide& OrderBook::opposite_for(Side side) {
  return side == Side::Buy ? asks_ : bids_;
}

ExecutionReport OrderBook::make_report(ExecType type, const Symbol& symbol,
                                       OrderId order_id, Quantity remaining,
                                       Quantity last_quantity, Price price,
                                       Price last_price,
                                       OrderId match_order_id,
                                       const std::string& text) const {
  ExecutionReport report;
  report.type = type;
  report.symbol = symbol;
  report.order_id = order_id;
  report.remaining = remaining;
  report.last_quantity = last_quantity;
  report.price = price;
  report.last_price = last_price;
  report.match_order_id = match_order_id;
  report.text = text;
  return report;
}

bool OrderBook::validate_new_order(const NewOrderRequest& request,
                                   ExecutionReport& rejection) const {
  if (request.symbol.empty()) {
    rejection = make_report(ExecType::Rejected, request.symbol, request.order_id,
                            0, 0, request.price, kInvalidPrice, 0,
                            "symbol is required");
    return false;
  }
  if (request.order_id == 0) {
    rejection = make_report(ExecType::Rejected, request.symbol, request.order_id,
                            0, 0, request.price, kInvalidPrice, 0,
                            "order_id must be non-zero");
    return false;
  }
  if (request.quantity == 0) {
    rejection = make_report(ExecType::Rejected, request.symbol, request.order_id,
                            0, 0, request.price, kInvalidPrice, 0,
                            "quantity must be positive");
    return false;
  }
  if (request.type == OrderType::Limit && request.price <= 0) {
    rejection = make_report(ExecType::Rejected, request.symbol, request.order_id,
                            0, 0, request.price, kInvalidPrice, 0,
                            "limit price must be positive");
    return false;
  }
  auto existing = orders_.find(request.order_id);
  if (existing != orders_.end()) {
    rejection = make_report(ExecType::Rejected, request.symbol, request.order_id,
                            existing->second.remaining_quantity, 0,
                            existing->second.price, kInvalidPrice, 0,
                            "duplicate order_id");
    return false;
  }
  return true;
}

bool OrderBook::crosses(const OrderRecord& incoming,
                        Price best_opposite_price) const {
  if (best_opposite_price == kInvalidPrice) {
    return false;
  }
  if (incoming.type == OrderType::Market) {
    return true;
  }
  if (incoming.side == Side::Buy) {
    return incoming.price >= best_opposite_price;
  }
  return incoming.price <= best_opposite_price;
}

OrderId OrderBook::next_live_order_id(PriceLevel& level) {
  while (!level.fifo.empty()) {
    const OrderId candidate = level.fifo.front();
    auto it = orders_.find(candidate);
    if (it == orders_.end() || it->second.remaining_quantity == 0 ||
        it->second.price != level.price) {
      level.fifo.pop_front();
      continue;
    }
    return candidate;
  }
  return 0;
}

MatchResult OrderBook::match_order(OrderRecord& incoming) {
  MatchResult result;
  BookSide& opposite = opposite_for(incoming.side);

  while (incoming.remaining_quantity > 0) {
    const Price best_price = opposite.best_price();
    if (!crosses(incoming, best_price)) {
      break;
    }

    PriceLevel* level = opposite.find_level(best_price);
    if (level == nullptr) {
      continue;
    }

    while (incoming.remaining_quantity > 0) {
      const OrderId maker_order_id = next_live_order_id(*level);
      if (maker_order_id == 0) {
        break;
      }

      auto maker_it = orders_.find(maker_order_id);
      if (maker_it == orders_.end()) {
        level->fifo.pop_front();
        continue;
      }

      OrderRecord& maker = maker_it->second;
      const Quantity fill_quantity =
          std::min(incoming.remaining_quantity, maker.remaining_quantity);

      maker.remaining_quantity -= fill_quantity;
      incoming.remaining_quantity -= fill_quantity;
      opposite.reduce_quantity(level->price, fill_quantity);

      Trade trade;
      trade.symbol = incoming.symbol;
      trade.maker_order_id = maker.order_id;
      trade.taker_order_id = incoming.order_id;
      trade.aggressor_side = incoming.side;
      trade.price = maker.price;
      trade.quantity = fill_quantity;
      result.trades.push_back(trade);

      result.reports.push_back(make_report(
          ExecType::Trade, maker.symbol, maker.order_id, maker.remaining_quantity,
          fill_quantity, maker.price, maker.price, incoming.order_id, "maker fill"));
      result.reports.push_back(
          make_report(ExecType::Trade, incoming.symbol, incoming.order_id,
                      incoming.remaining_quantity, fill_quantity, incoming.price,
                      maker.price, maker.order_id, "taker fill"));

      if (maker.remaining_quantity == 0) {
        level->fifo.pop_front();
        orders_.erase(maker_it);
      }
    }
  }

  return result;
}

MatchResult OrderBook::submit_order(const NewOrderRequest& request,
                                    Sequence sequence) {
  MatchResult result;
  ExecutionReport rejection;
  if (!validate_new_order(request, rejection)) {
    result.reports.push_back(rejection);
    return result;
  }

  OrderRecord incoming;
  incoming.order_id = request.order_id;
  incoming.symbol = request.symbol;
  incoming.side = request.side;
  incoming.type = request.type;
  incoming.price = request.type == OrderType::Market ? kInvalidPrice : request.price;
  incoming.original_quantity = request.quantity;
  incoming.remaining_quantity = request.quantity;
  incoming.arrival_sequence = sequence;

  result.reports.push_back(make_report(
      ExecType::Accepted, incoming.symbol, incoming.order_id,
      incoming.remaining_quantity, 0, incoming.price, kInvalidPrice, 0,
      "accepted"));

  result.append(match_order(incoming));

  if (incoming.remaining_quantity > 0 && incoming.type == OrderType::Limit) {
    side_for(incoming.side)
        .add_order(incoming.order_id, incoming.price, incoming.remaining_quantity);
    orders_.emplace(incoming.order_id, incoming);
    return result;
  }

  if (incoming.remaining_quantity > 0 && incoming.type == OrderType::Market) {
    result.reports.push_back(make_report(
        ExecType::Cancelled, incoming.symbol, incoming.order_id, 0,
        incoming.remaining_quantity, incoming.price, kInvalidPrice, 0,
        "market remainder cancelled"));
  }

  return result;
}

MatchResult OrderBook::cancel_order(const CancelOrderRequest& request) {
  MatchResult result;
  auto it = orders_.find(request.order_id);
  if (it == orders_.end() || (!request.symbol.empty() && request.symbol != it->second.symbol)) {
    result.reports.push_back(make_report(ExecType::Rejected, request.symbol,
                                         request.order_id, 0, 0, kInvalidPrice,
                                         kInvalidPrice, 0, "order not found"));
    return result;
  }

  OrderRecord existing = it->second;
  side_for(existing.side).reduce_quantity(existing.price,
                                          existing.remaining_quantity);
  orders_.erase(it);

  result.reports.push_back(make_report(
      ExecType::Cancelled, existing.symbol, existing.order_id, 0,
      existing.remaining_quantity, existing.price, existing.price, 0,
      "cancelled"));
  return result;
}

MatchResult OrderBook::modify_order(const ModifyOrderRequest& request,
                                    Sequence sequence) {
  MatchResult result;
  auto it = orders_.find(request.order_id);
  if (it == orders_.end() || (!request.symbol.empty() && request.symbol != it->second.symbol)) {
    result.reports.push_back(make_report(ExecType::Rejected, request.symbol,
                                         request.order_id, 0, 0, kInvalidPrice,
                                         kInvalidPrice, 0, "order not found"));
    return result;
  }

  if (request.new_price <= 0 || request.new_quantity == 0) {
    result.reports.push_back(
        make_report(ExecType::Rejected, it->second.symbol, it->second.order_id,
                    it->second.remaining_quantity, 0, it->second.price,
                    kInvalidPrice, 0, "invalid replacement values"));
    return result;
  }

  if (it->second.type != OrderType::Limit) {
    result.reports.push_back(
        make_report(ExecType::Rejected, it->second.symbol, it->second.order_id,
                    it->second.remaining_quantity, 0, it->second.price,
                    kInvalidPrice, 0, "only limit orders can be modified"));
    return result;
  }

  OrderRecord existing = it->second;
  side_for(existing.side).reduce_quantity(existing.price,
                                          existing.remaining_quantity);
  orders_.erase(it);

  result.reports.push_back(make_report(
      ExecType::Replaced, existing.symbol, existing.order_id, 0,
      existing.remaining_quantity, existing.price, existing.price, 0,
      "replaced"));

  NewOrderRequest replacement;
  replacement.order_id = existing.order_id;
  replacement.symbol = existing.symbol;
  replacement.side = existing.side;
  replacement.type = OrderType::Limit;
  replacement.price = request.new_price;
  replacement.quantity = request.new_quantity;

  result.append(submit_order(replacement, sequence));
  return result;
}

Price OrderBook::best_bid() { return bids_.best_price(); }

Price OrderBook::best_ask() { return asks_.best_price(); }

Quantity OrderBook::open_quantity(OrderId order_id) const {
  auto it = orders_.find(order_id);
  if (it == orders_.end()) {
    return 0;
  }
  return it->second.remaining_quantity;
}

bool OrderBook::has_order(OrderId order_id) const {
  return orders_.find(order_id) != orders_.end();
}

}  // namespace tradingengine

