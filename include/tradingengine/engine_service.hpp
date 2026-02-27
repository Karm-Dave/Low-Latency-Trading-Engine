#pragma once

#include <cstddef>
#include <memory>

#include "tradingengine/lockfree_mpsc_queue.hpp"
#include "tradingengine/matching_engine.hpp"

namespace tradingengine {

struct EngineCommand {
  enum class Type : std::uint8_t { NewOrder = 0, CancelOrder = 1, ModifyOrder = 2 };

  Type type = Type::NewOrder;
  NewOrderRequest new_order;
  CancelOrderRequest cancel_order;
  ModifyOrderRequest modify_order;
};

class EngineService {
 public:
  EngineService();

  bool submit_new(const NewOrderRequest& request);
  bool submit_cancel(const CancelOrderRequest& request);
  bool submit_modify(const ModifyOrderRequest& request);

  MatchResult drain_once(std::size_t max_commands = 4096);

  MatchingEngine& engine() { return engine_; }
  const MatchingEngine& engine() const { return engine_; }
  std::size_t queued_commands() const { return ingress_->approximate_size(); }

 private:
  static constexpr std::size_t kQueueCapacity = 1u << 15;
  using IngressQueue = LockFreeMPSCQueue<EngineCommand, kQueueCapacity>;

  MatchingEngine engine_;
  std::unique_ptr<IngressQueue> ingress_;
};

}  // namespace tradingengine
