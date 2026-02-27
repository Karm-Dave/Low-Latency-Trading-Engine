# Trading Engine Architecture

## Design Goals
- Ultra-low-latency order matching with deterministic FIFO price-time priority.
- Cache-conscious data structures for hot paths.
- Horizontal producer scalability through lock-free command ingress.

## Module Layout
- `include/tradingengine/types.hpp`
  - Core numeric types and enums (`Side`, `OrderType`, `ExecType`).
- `include/tradingengine/order.hpp`
  - API-level request and event payloads.
- `include/tradingengine/book_side.hpp` + `src/core/book_side.cpp`
  - One side of book (`bid` or `ask`) using:
    - hash map: `price -> PriceLevel`
    - heap: best price discovery in O(log N)
    - deque: FIFO queue within each price level
- `include/tradingengine/order_book.hpp` + `src/core/order_book.cpp`
  - Matching logic, order lifecycle, and fast `order_id -> order` lookup.
- `include/tradingengine/matching_engine.hpp` + `src/core/matching_engine.cpp`
  - Multi-symbol routing and sequence numbering.
- `include/tradingengine/lockfree_mpsc_queue.hpp`
  - Bounded lock-free MPSC queue for command ingestion.
- `include/tradingengine/engine_service.hpp` + `src/infra/engine_service.cpp`
  - Parallel producer interface + single-consumer matching core.
- `tests/matching_engine_tests.cpp`
  - Functional and concurrent validation.
- `apps/benchmark.cpp`
  - Throughput/latency baseline benchmark runner.

## Matching Behavior
- Price-time priority:
  - Best price selected first.
  - FIFO within each price level.
- Supports:
  - limit orders
  - market orders
  - partial fills
  - cancel requests
  - modify requests (replace semantics; priority reset)
  - time-in-force policy:
    - `GTC` (book remainder)
    - `IOC` (cancel remainder)
    - `FOK` (execute only if fully fillable)

## Protocol Semantics
Execution lifecycle emits normalized execution reports:
- `Accepted`
- `Trade`
- `Cancelled`
- `Replaced`
- `Rejected`
- includes exchange-style fields:
  - `sequence`
  - `exec_id`
  - `status`
  - `cumulative_quantity`
  - `remaining` (leaves quantity)

This mirrors common exchange protocol states used in FIX-like order management workflows.

## Performance Notes
- Price discovery avoids scanning all levels with a heap + lazy stale cleanup.
- Order access is O(1) average via hash map keyed by `order_id`.
- Cancel/replace avoid deep queue surgery by lazy FIFO cleanup, minimizing random memory writes.
- Command ingestion is lock-free for producers, enabling scalable fan-in.
- Benchmark app reports both:
  - core match-path latency
  - concurrent ingress + matching latency
