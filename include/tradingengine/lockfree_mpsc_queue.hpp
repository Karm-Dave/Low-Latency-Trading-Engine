#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace tradingengine {

template <typename T, std::size_t Capacity>
class LockFreeMPSCQueue {
  static_assert(Capacity >= 2, "Capacity must be at least 2");

 public:
  LockFreeMPSCQueue() : tail_(0), head_(0) {
    for (std::size_t i = 0; i < Capacity; ++i) {
      buffer_[i].sequence.store(i, std::memory_order_relaxed);
    }
  }

  bool enqueue(const T& value) { return enqueue_impl(value); }
  bool enqueue(T&& value) { return enqueue_impl(std::move(value)); }

  bool dequeue(T& output) {
    Cell& cell = buffer_[head_ % Capacity];
    const std::size_t sequence = cell.sequence.load(std::memory_order_acquire);
    const std::intptr_t diff = static_cast<std::intptr_t>(sequence) -
                               static_cast<std::intptr_t>(head_ + 1);
    if (diff < 0) {
      return false;
    }
    if (diff > 0) {
      return false;
    }

    output = std::move(cell.data);
    cell.sequence.store(head_ + Capacity, std::memory_order_release);
    ++head_;
    return true;
  }

  std::size_t approximate_size() const {
    const std::size_t tail = tail_.load(std::memory_order_relaxed);
    return (tail >= head_) ? (tail - head_) : 0;
  }

 private:
  struct alignas(64) Cell {
    std::atomic<std::size_t> sequence;
    T data;
  };

  template <typename V>
  bool enqueue_impl(V&& value) {
    std::size_t pos = tail_.load(std::memory_order_relaxed);
    for (;;) {
      Cell& cell = buffer_[pos % Capacity];
      const std::size_t sequence = cell.sequence.load(std::memory_order_acquire);
      const std::intptr_t diff = static_cast<std::intptr_t>(sequence) -
                                 static_cast<std::intptr_t>(pos);
      if (diff == 0) {
        if (tail_.compare_exchange_weak(pos, pos + 1,
                                        std::memory_order_relaxed,
                                        std::memory_order_relaxed)) {
          cell.data = std::forward<V>(value);
          cell.sequence.store(pos + 1, std::memory_order_release);
          return true;
        }
        continue;
      }
      if (diff < 0) {
        return false;
      }
      pos = tail_.load(std::memory_order_relaxed);
    }
  }

  alignas(64) std::array<Cell, Capacity> buffer_;
  alignas(64) std::atomic<std::size_t> tail_;
  alignas(64) std::size_t head_;
};

}  // namespace tradingengine

