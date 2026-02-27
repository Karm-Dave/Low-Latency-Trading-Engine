#pragma once

#include <cstdint>
#include <string>

namespace tradingengine {

using OrderId = std::uint64_t;
using Price = std::int64_t;
using Quantity = std::uint64_t;
using Sequence = std::uint64_t;
using Symbol = std::string;

constexpr Price kInvalidPrice = static_cast<Price>(-1);

enum class Side : std::uint8_t { Buy = 0, Sell = 1 };
enum class OrderType : std::uint8_t { Limit = 0, Market = 1 };
enum class ExecType : std::uint8_t {
  Accepted = 0,
  Trade = 1,
  Cancelled = 2,
  Replaced = 3,
  Rejected = 4
};

}  // namespace tradingengine

