#include "tradingengine/order_book.hpp"

#include <algorithm>
#include <utility>

namespace tradingengine {

OrderBook::OrderBook(Symbol symbol)
    : symbol_(std::move(symbol)),
      bids_(Side::Buy),
      asks_(Side::Sell),
      next_exec_id_(1) {
  orders_.reserve(1u << 15);
}

BookSide& OrderBook::side_for(Side side) {
  return side == Side::Buy ? bids_ : asks_;
}

const BookSide& OrderBook::side_for(Side side) const {
  return side == Side::Buy ? bids_ : asks_;
}

BookSide& OrderBook::opposite_for(Side side) {
  return side == Side::Buy ? asks_ : bids_;
}

const BookSide& OrderBook::opposite_for(Side side) const {
  return side == Side::Buy ? asks_ : bids_;
}

Sequence OrderBook::next_exec_id() { return next_exec_id_++; }

OrderStatus OrderBook::status_for_remaining(Quantity remaining) const {
  return remaining == 0 ? OrderStatus::Filled : OrderStatus::PartiallyFilled;
}

ExecutionReport OrderBook::make_report(ExecType type, OrderStatus status,
                                       OrderId order_id,
                                       Quantity cumulative_quantity,
                                       Quantity remaining,
                                       Quantity last_quantity, Price price,
                                       Price last_price,
                                       OrderId match_order_id,
                                       const std::string& text) {
  ExecutionReport report;
  report.type = type;
  report.status = status;
  report.symbol = symbol_;
  report.order_id = order_id;
  report.sequence = next_exec_id_;
  report.exec_id = next_exec_id();
  report.cumulative_quantity = cumulative_quantity;
  report.remaining = remaining;
  report.last_quantity = last_quantity;
  report.price = price;
  report.last_price = last_price;
  report.match_order_id = match_order_id;
  report.text = text;
  return report;
}

bool OrderBook::validate_new_order(const NewOrderRequest& request,
                                   ExecutionReport& rejection) {
  if (request.symbol.empty()) {
    rejection =
        make_report(ExecType::Rejected, OrderStatus::Rejected, request.order_id,
                    0, 0, 0, request.price, kInvalidPrice, 0,
                    "symbol is required");
    return false;
  }
  if (request.order_id == 0) {
    rejection =
        make_report(ExecType::Rejected, OrderStatus::Rejected, request.order_id,
                    0, 0, 0, request.price, kInvalidPrice, 0,
                    "order_id must be non-zero");
    return false;
  }
  if (request.quantity == 0) {
    rejection =
        make_report(ExecType::Rejected, OrderStatus::Rejected, request.order_id,
                    0, 0, 0, request.price, kInvalidPrice, 0,
                    "quantity must be positive");
    return false;
  }
  if (request.type == OrderType::Limit && request.price <= 0) {
    rejection =
        make_report(ExecType::Rejected, OrderStatus::Rejected, request.order_id,
                    0, 0, 0, request.price, kInvalidPrice, 0,
                    "limit price must be positive");
    return false;
  }
  auto existing = orders_.find(request.order_id);
  if (existing != orders_.end()) {
    rejection = make_report(ExecType::Rejected, OrderStatus::Rejected,
                            request.order_id,
                            existing->second.cumulative_quantity,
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

TimeInForce OrderBook::effective_tif(const OrderRecord& incoming) const {
  if (incoming.type == OrderType::Market) {
    return TimeInForce::IOC;
  }
  return incoming.tif;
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

bool OrderBook::can_fully_fill(const OrderRecord& incoming) const {
  Quantity available_quantity = 0;
  const BookSide& opposite = opposite_for(incoming.side);
  const std::vector<Price> levels = opposite.price_ladder();

  for (const Price price : levels) {
    if (!crosses(incoming, price)) {
      break;
    }
    const PriceLevel* level = opposite.find_level(price);
    if (level == nullptr) {
      continue;
    }

    for (const OrderId order_id : level->fifo) {
      auto maker_it = orders_.find(order_id);
      if (maker_it == orders_.end()) {
        continue;
      }
      if (maker_it->second.price != price || maker_it->second.remaining_quantity == 0) {
        continue;
      }
      available_quantity += maker_it->second.remaining_quantity;
      if (available_quantity >= incoming.remaining_quantity) {
        return true;
      }
    }
  }
  return available_quantity >= incoming.remaining_quantity;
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
      maker.cumulative_quantity += fill_quantity;
      incoming.remaining_quantity -= fill_quantity;
      incoming.cumulative_quantity += fill_quantity;
      opposite.reduce_quantity(level->price, fill_quantity);

      Trade trade;
      trade.symbol = symbol_;
      trade.maker_order_id = maker.order_id;
      trade.taker_order_id = incoming.order_id;
      trade.aggressor_side = incoming.side;
      trade.price = maker.price;
      trade.quantity = fill_quantity;
      result.trades.push_back(trade);

      result.reports.push_back(make_report(
          ExecType::Trade, status_for_remaining(maker.remaining_quantity),
          maker.order_id, maker.cumulative_quantity, maker.remaining_quantity,
          fill_quantity, maker.price, maker.price, incoming.order_id,
          "maker fill"));
      result.reports.push_back(make_report(
          ExecType::Trade, status_for_remaining(incoming.remaining_quantity),
          incoming.order_id, incoming.cumulative_quantity,
          incoming.remaining_quantity, fill_quantity, incoming.price, maker.price,
          maker.order_id, "taker fill"));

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
  incoming.side = request.side;
  incoming.type = request.type;
  incoming.tif = request.tif;
  incoming.price = request.type == OrderType::Market ? kInvalidPrice : request.price;
  incoming.original_quantity = request.quantity;
  incoming.remaining_quantity = request.quantity;
  incoming.arrival_sequence = sequence;

  result.reports.push_back(make_report(
      ExecType::Accepted, OrderStatus::New, incoming.order_id,
      incoming.cumulative_quantity, incoming.remaining_quantity, 0, incoming.price,
      kInvalidPrice, 0, "accepted"));

  const TimeInForce tif = effective_tif(incoming);
  if (tif == TimeInForce::FOK && !can_fully_fill(incoming)) {
    result.reports.push_back(make_report(
        ExecType::Cancelled, OrderStatus::Cancelled, incoming.order_id,
        incoming.cumulative_quantity, 0, incoming.remaining_quantity, incoming.price,
        kInvalidPrice, 0, "fok not fully fillable"));
    return result;
  }

  result.append(match_order(incoming));

  if (incoming.remaining_quantity > 0 && incoming.type == OrderType::Limit &&
      tif == TimeInForce::GTC) {
    side_for(incoming.side)
        .add_order(incoming.order_id, incoming.price, incoming.remaining_quantity);
    orders_.emplace(incoming.order_id, incoming);
    return result;
  }

  if (incoming.remaining_quantity > 0) {
    result.reports.push_back(make_report(
        ExecType::Cancelled, OrderStatus::Cancelled, incoming.order_id,
        incoming.cumulative_quantity, 0, incoming.remaining_quantity, incoming.price,
        kInvalidPrice, 0, "unfilled remainder cancelled"));
  }

  return result;
}

MatchResult OrderBook::cancel_order(const CancelOrderRequest& request) {
  MatchResult result;
  auto it = orders_.find(request.order_id);
  if (it == orders_.end()) {
    result.reports.push_back(make_report(ExecType::Rejected, OrderStatus::Rejected,
                                         request.order_id, 0, 0, 0, kInvalidPrice,
                                         kInvalidPrice, 0, "order not found"));
    return result;
  }

  OrderRecord existing = it->second;
  side_for(existing.side).reduce_quantity(existing.price,
                                          existing.remaining_quantity);
  orders_.erase(it);

  result.reports.push_back(make_report(
      ExecType::Cancelled, OrderStatus::Cancelled, existing.order_id,
      existing.cumulative_quantity, 0, existing.remaining_quantity,
      existing.price, existing.price, 0, "cancelled"));
  return result;
}

MatchResult OrderBook::modify_order(const ModifyOrderRequest& request,
                                    Sequence sequence) {
  MatchResult result;
  auto it = orders_.find(request.order_id);
  if (it == orders_.end()) {
    result.reports.push_back(make_report(ExecType::Rejected, OrderStatus::Rejected,
                                         request.order_id, 0, 0, 0, kInvalidPrice,
                                         kInvalidPrice, 0, "order not found"));
    return result;
  }

  if (request.new_price <= 0 || request.new_quantity == 0) {
    result.reports.push_back(make_report(
        ExecType::Rejected, OrderStatus::Rejected, it->second.order_id,
        it->second.cumulative_quantity, it->second.remaining_quantity, 0,
        it->second.price, kInvalidPrice, 0, "invalid replacement values"));
    return result;
  }

  if (it->second.type != OrderType::Limit) {
    result.reports.push_back(make_report(
        ExecType::Rejected, OrderStatus::Rejected, it->second.order_id,
        it->second.cumulative_quantity, it->second.remaining_quantity, 0,
        it->second.price, kInvalidPrice, 0,
        "only limit orders can be modified"));
    return result;
  }

  if (it->second.cumulative_quantity != 0) {
    result.reports.push_back(make_report(
        ExecType::Rejected, OrderStatus::Rejected, it->second.order_id,
        it->second.cumulative_quantity, it->second.remaining_quantity, 0,
        it->second.price, kInvalidPrice, 0,
        "cannot modify partially filled order"));
    return result;
  }

  OrderRecord existing = it->second;
  side_for(existing.side).reduce_quantity(existing.price,
                                          existing.remaining_quantity);
  orders_.erase(it);

  result.reports.push_back(make_report(
      ExecType::Replaced, OrderStatus::Replaced, existing.order_id,
      existing.cumulative_quantity, 0, existing.remaining_quantity,
      existing.price, existing.price, 0, "replaced"));

  NewOrderRequest replacement;
  replacement.order_id = existing.order_id;
  replacement.symbol = symbol_;
  replacement.side = existing.side;
  replacement.type = OrderType::Limit;
  replacement.price = request.new_price;
  replacement.quantity = request.new_quantity;
  replacement.tif = existing.tif;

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
