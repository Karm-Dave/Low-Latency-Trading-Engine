#include "tradingengine/engine_service.hpp"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <thread>
#include <vector>

namespace {

std::size_t count_reports(const tradingengine::MatchResult& result,
                          tradingengine::ExecType type) {
  std::size_t count = 0;
  for (const auto& report : result.reports) {
    if (report.type == type) {
      ++count;
    }
  }
  return count;
}

}  // namespace

int main() {
  tradingengine::EngineService service;

  const std::size_t producer_count = 4;
  const std::size_t per_producer = 5000;
  const std::size_t total_orders = producer_count * per_producer;
  const auto start = std::chrono::high_resolution_clock::now();

  std::vector<std::thread> producers;
  producers.reserve(producer_count);
  for (std::size_t producer = 0; producer < producer_count; ++producer) {
    producers.emplace_back([producer, per_producer, &service]() {
      for (std::size_t i = 0; i < per_producer; ++i) {
        const auto order_id = static_cast<tradingengine::OrderId>(
            1000000 + producer * per_producer + i + 1);
        const bool buy_side = (i % 2) == 0;
        const tradingengine::Price price = buy_side ? 10000 : 10010;
        tradingengine::NewOrderRequest request{
            order_id, "BENCH",
            buy_side ? tradingengine::Side::Buy : tradingengine::Side::Sell,
            tradingengine::OrderType::Limit, price, 10};

        while (!service.submit_new(request)) {
          std::this_thread::yield();
        }
      }
    });
  }

  for (auto& producer : producers) {
    producer.join();
  }

  std::size_t accepted = 0;
  while (accepted < total_orders) {
    tradingengine::MatchResult batch = service.drain_once(1024);
    accepted += count_reports(batch, tradingengine::ExecType::Accepted);
  }

  const auto end = std::chrono::high_resolution_clock::now();
  const auto elapsed_ns =
      std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();

  const double avg_ns = static_cast<double>(elapsed_ns) /
                        static_cast<double>(total_orders);
  std::cout << "Producers=" << producer_count << ", total orders=" << total_orders
            << ", elapsed=" << elapsed_ns << " ns, avg=" << avg_ns
            << " ns/order\n";
  return 0;
}
