#include "tradingengine/engine_service.hpp"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <atomic>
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
  {
    tradingengine::MatchingEngine engine;
    const std::size_t core_orders = 200000;
    std::size_t core_trades = 0;
    const auto core_start = std::chrono::high_resolution_clock::now();
    for (std::size_t i = 1; i <= core_orders; ++i) {
      const bool buy_side = (i % 2) == 0;
      const tradingengine::Price price = buy_side ? 10020 : 10000;
      tradingengine::MatchResult result = engine.submit_order(
          tradingengine::NewOrderRequest{
              static_cast<tradingengine::OrderId>(2000000 + i), "CORE",
              buy_side ? tradingengine::Side::Buy : tradingengine::Side::Sell,
              tradingengine::OrderType::Limit, price, 1});
      core_trades += result.trades.size();
    }
    const auto core_end = std::chrono::high_resolution_clock::now();
    const auto core_elapsed_ns =
        std::chrono::duration_cast<std::chrono::nanoseconds>(core_end - core_start)
            .count();
    const double core_avg_trade_ns =
        core_trades == 0
            ? 0.0
            : static_cast<double>(core_elapsed_ns) /
                  static_cast<double>(core_trades);

    std::cout << "CoreMatch total_orders=" << core_orders
              << ", trades=" << core_trades << ", elapsed=" << core_elapsed_ns
              << " ns, avg_trade=" << core_avg_trade_ns << " ns\n";
  }

  tradingengine::EngineService service;

  const std::size_t producer_count = 4;
  const std::size_t per_producer = 5000;
  const std::size_t total_orders = producer_count * per_producer;
  std::atomic<std::size_t> accepted(0);
  std::atomic<std::size_t> trades(0);
  std::atomic<bool> producers_done(false);

  const auto start = std::chrono::high_resolution_clock::now();

  std::thread consumer([&service, &accepted, &trades, &producers_done]() {
    while (!producers_done.load(std::memory_order_acquire) ||
           service.queued_commands() != 0) {
      tradingengine::MatchResult batch = service.drain_once(2048);
      accepted.fetch_add(count_reports(batch, tradingengine::ExecType::Accepted),
                         std::memory_order_relaxed);
      trades.fetch_add(batch.trades.size(), std::memory_order_relaxed);

      if (batch.total_events() == 0) {
        std::this_thread::yield();
      }
    }
  });

  std::vector<std::thread> producers;
  producers.reserve(producer_count);
  for (std::size_t producer = 0; producer < producer_count; ++producer) {
    producers.emplace_back([producer, per_producer, &service]() {
      for (std::size_t i = 0; i < per_producer; ++i) {
        const auto order_id = static_cast<tradingengine::OrderId>(
            1000000 + producer * per_producer + i + 1);
        const bool buy_side = (i % 2) == 0;
        const tradingengine::Price price = buy_side ? 10020 : 10000;
        tradingengine::NewOrderRequest request{
            order_id, "BENCH",
            buy_side ? tradingengine::Side::Buy : tradingengine::Side::Sell,
            tradingengine::OrderType::Limit, price, 1};

        while (!service.submit_new(request)) {
          std::this_thread::yield();
        }
      }
    });
  }

  for (auto& producer : producers) {
    producer.join();
  }
  producers_done.store(true, std::memory_order_release);
  consumer.join();

  const auto end = std::chrono::high_resolution_clock::now();
  const auto elapsed_ns =
      std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();

  const double avg_order_ns =
      static_cast<double>(elapsed_ns) / static_cast<double>(total_orders);
  const double avg_trade_ns =
      trades.load(std::memory_order_relaxed) == 0
          ? 0.0
          : static_cast<double>(elapsed_ns) /
                static_cast<double>(trades.load(std::memory_order_relaxed));
  std::cout << "Producers=" << producer_count << ", total orders=" << total_orders
            << ", accepted=" << accepted.load(std::memory_order_relaxed)
            << ", trades=" << trades.load(std::memory_order_relaxed)
            << ", elapsed=" << elapsed_ns
            << " ns, avg_order=" << avg_order_ns << " ns, avg_trade="
            << avg_trade_ns << " ns\n";
  return 0;
}
