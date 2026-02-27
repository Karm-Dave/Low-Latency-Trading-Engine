#include "tradingengine/engine_service.hpp"

namespace tradingengine {

EngineService::EngineService() : ingress_(new IngressQueue()) {}

bool EngineService::submit_new(const NewOrderRequest& request) {
  EngineCommand command;
  command.type = EngineCommand::Type::NewOrder;
  command.new_order = request;
  return ingress_->enqueue(std::move(command));
}

bool EngineService::submit_cancel(const CancelOrderRequest& request) {
  EngineCommand command;
  command.type = EngineCommand::Type::CancelOrder;
  command.cancel_order = request;
  return ingress_->enqueue(std::move(command));
}

bool EngineService::submit_modify(const ModifyOrderRequest& request) {
  EngineCommand command;
  command.type = EngineCommand::Type::ModifyOrder;
  command.modify_order = request;
  return ingress_->enqueue(std::move(command));
}

MatchResult EngineService::drain_once(std::size_t max_commands) {
  MatchResult aggregate;
  EngineCommand command;
  std::size_t processed = 0;

  while (processed < max_commands && ingress_->dequeue(command)) {
    switch (command.type) {
      case EngineCommand::Type::NewOrder:
        aggregate.append(engine_.submit_order(command.new_order));
        break;
      case EngineCommand::Type::CancelOrder:
        aggregate.append(engine_.cancel_order(command.cancel_order));
        break;
      case EngineCommand::Type::ModifyOrder:
        aggregate.append(engine_.modify_order(command.modify_order));
        break;
    }
    ++processed;
  }

  return aggregate;
}

}  // namespace tradingengine
