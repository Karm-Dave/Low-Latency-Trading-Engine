#include "tradingengine/matching_engine.hpp"
#include "tradingengine/engine_service.hpp"

#include <iostream>
#include <string>
#include <thread>
#include <vector>

#define ASSERT_TRUE(condition)                                                 \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::cerr << __FUNCTION__ << ":" << __LINE__ << " assertion failed: "   \
                << #condition << '\n';                                         \
      return false;                                                            \
    }                                                                          \
  } while (0)

#define ASSERT_EQ(lhs, rhs) ASSERT_TRUE((lhs) == (rhs))

namespace {

using tradingengine::CancelOrderRequest;
using tradingengine::ExecType;
using tradingengine::EngineService;
using tradingengine::MatchResult;
using tradingengine::MatchingEngine;
using tradingengine::ModifyOrderRequest;
using tradingengine::NewOrderRequest;
using tradingengine::OrderType;
using tradingengine::Side;

std::size_t count_reports(const MatchResult& result, ExecType type) {
  std::size_t count = 0;
  for (const auto& report : result.reports) {
    if (report.type == type) {
      ++count;
    }
  }
  return count;
}

bool test_fifo_price_time_priority() {
  MatchingEngine engine;

  engine.submit_order(NewOrderRequest{1, "AAPL", Side::Sell, OrderType::Limit,
                                      10000, 50});
  engine.submit_order(NewOrderRequest{2, "AAPL", Side::Sell, OrderType::Limit,
                                      10000, 25});

  const MatchResult result = engine.submit_order(
      NewOrderRequest{3, "AAPL", Side::Buy, OrderType::Limit, 10100, 60});

  ASSERT_EQ(result.trades.size(), static_cast<std::size_t>(2));
  ASSERT_EQ(result.trades[0].maker_order_id, 1ULL);
  ASSERT_EQ(result.trades[0].quantity, 50ULL);
  ASSERT_EQ(result.trades[1].maker_order_id, 2ULL);
  ASSERT_EQ(result.trades[1].quantity, 10ULL);

  ASSERT_TRUE(!engine.has_order("AAPL", 1));
  ASSERT_TRUE(engine.has_order("AAPL", 2));
  ASSERT_EQ(engine.open_quantity("AAPL", 2), 15ULL);
  ASSERT_EQ(engine.best_ask("AAPL"), 10000);
  return true;
}

bool test_market_order_partial_fill() {
  MatchingEngine engine;

  engine.submit_order(NewOrderRequest{11, "MSFT", Side::Sell, OrderType::Limit,
                                      100, 10});
  engine.submit_order(NewOrderRequest{12, "MSFT", Side::Sell, OrderType::Limit,
                                      101, 20});

  const MatchResult result = engine.submit_order(
      NewOrderRequest{13, "MSFT", Side::Buy, OrderType::Market, 0, 25});

  ASSERT_EQ(result.trades.size(), static_cast<std::size_t>(2));
  ASSERT_EQ(result.trades[0].price, 100);
  ASSERT_EQ(result.trades[0].quantity, 10ULL);
  ASSERT_EQ(result.trades[1].price, 101);
  ASSERT_EQ(result.trades[1].quantity, 15ULL);
  ASSERT_TRUE(!engine.has_order("MSFT", 11));
  ASSERT_EQ(engine.open_quantity("MSFT", 12), 5ULL);
  ASSERT_TRUE(!engine.has_order("MSFT", 13));
  return true;
}

bool test_cancel_and_reject_paths() {
  MatchingEngine engine;

  engine.submit_order(NewOrderRequest{21, "NVDA", Side::Buy, OrderType::Limit,
                                      400, 30});
  const MatchResult cancel_result =
      engine.cancel_order(CancelOrderRequest{"NVDA", 21});
  ASSERT_EQ(count_reports(cancel_result, ExecType::Cancelled),
            static_cast<std::size_t>(1));
  ASSERT_TRUE(!engine.has_order("NVDA", 21));

  const MatchResult missing_cancel =
      engine.cancel_order(CancelOrderRequest{"NVDA", 999});
  ASSERT_EQ(count_reports(missing_cancel, ExecType::Rejected),
            static_cast<std::size_t>(1));
  return true;
}

bool test_modify_resets_priority_and_price() {
  MatchingEngine engine;

  engine.submit_order(NewOrderRequest{31, "TSLA", Side::Buy, OrderType::Limit,
                                      1000, 10});
  engine.submit_order(NewOrderRequest{32, "TSLA", Side::Buy, OrderType::Limit,
                                      1000, 10});

  const MatchResult modify_result =
      engine.modify_order(ModifyOrderRequest{"TSLA", 31, 1010, 10});
  ASSERT_EQ(count_reports(modify_result, ExecType::Replaced),
            static_cast<std::size_t>(1));
  ASSERT_EQ(engine.best_bid("TSLA"), 1010);

  const MatchResult trade_result = engine.submit_order(
      NewOrderRequest{33, "TSLA", Side::Sell, OrderType::Market, 0, 10});

  ASSERT_EQ(trade_result.trades.size(), static_cast<std::size_t>(1));
  ASSERT_EQ(trade_result.trades[0].maker_order_id, 31ULL);
  ASSERT_EQ(trade_result.trades[0].price, 1010);
  ASSERT_TRUE(!engine.has_order("TSLA", 31));
  ASSERT_TRUE(engine.has_order("TSLA", 32));
  return true;
}

bool test_lockfree_mpsc_ingress() {
  EngineService service;
  const std::size_t producer_count = 4;
  const std::size_t per_producer = 500;
  const std::size_t total_orders = producer_count * per_producer;

  std::vector<std::thread> producers;
  producers.reserve(producer_count);
  for (std::size_t producer = 0; producer < producer_count; ++producer) {
    producers.emplace_back([producer, per_producer, &service]() {
      for (std::size_t i = 0; i < per_producer; ++i) {
        const auto order_id =
            static_cast<tradingengine::OrderId>(100000 + producer * per_producer + i + 1);
        const bool buy_side = (i % 2) == 0;
        const tradingengine::Price price = buy_side ? 100 : 110;
        NewOrderRequest request{
            order_id, "CONC",
            buy_side ? Side::Buy : Side::Sell,
            OrderType::Limit, price, 1};

        while (!service.submit_new(request)) {
          std::this_thread::yield();
        }
      }
    });
  }

  for (auto& producer : producers) {
    producer.join();
  }

  MatchResult aggregate;
  std::size_t accepted = 0;
  while (accepted < total_orders) {
    MatchResult batch = service.drain_once(512);
    accepted += count_reports(batch, ExecType::Accepted);
    aggregate.append(std::move(batch));
  }

  ASSERT_EQ(accepted, total_orders);
  ASSERT_EQ(service.engine().open_order_count("CONC"), total_orders);
  return true;
}

}  // namespace

int main() {
  struct TestCase {
    const char* name;
    bool (*fn)();
  };

  const std::vector<TestCase> tests = {
      {"FIFO price-time", test_fifo_price_time_priority},
      {"Market partial fill", test_market_order_partial_fill},
      {"Cancel + reject", test_cancel_and_reject_paths},
      {"Modify flow", test_modify_resets_priority_and_price},
      {"Lock-free ingress", test_lockfree_mpsc_ingress},
  };

  std::size_t passed = 0;
  for (const auto& test : tests) {
    const bool ok = test.fn();
    if (!ok) {
      std::cerr << "[FAIL] " << test.name << '\n';
      continue;
    }
    ++passed;
    std::cout << "[PASS] " << test.name << '\n';
  }

  if (passed != tests.size()) {
    std::cerr << passed << "/" << tests.size() << " tests passed\n";
    return 1;
  }

  std::cout << "All " << passed << " tests passed\n";
  return 0;
}
