# Low-Latency Trading Engine

A modular C++ matching engine focused on deterministic price-time matching, lock-free command ingress, and practical low-latency behavior for HFT-style workloads.

---

## Highlights

- FIFO price-time priority matching
- Order types: `Limit`, `Market`
- Time-in-force: `GTC`, `IOC`, `FOK`
- Full lifecycle: accept, trade, cancel, replace, reject
- Lock-free MPSC ingress for concurrent producers
- Per-symbol order books with heap + hash-map hot-path design

---

## System View

```mermaid
flowchart LR
    P1[Producer Thread 1] --> Q[Lock-Free MPSC Queue]
    P2[Producer Thread 2] --> Q
    P3[Producer Thread N] --> Q
    Q --> C[Single Consumer / Matching Core]
    C --> B[Symbol OrderBook]
    B --> E[Execution Reports + Trades]
```

---

## Core Components

| Module | Responsibility |
|---|---|
| `EngineService` | Concurrent ingress and batched drain into core |
| `LockFreeMPSCQueue` | Wait-free style producer path + single consumer dequeue |
| `MatchingEngine` | Symbol routing and sequence numbering |
| `OrderBook` | Matching logic, order state, TIF rules |
| `BookSide` | Best-price discovery + FIFO levels (`heap + unordered_map + deque`) |

---

## Matching Semantics

- **Best price first**
  - Buy order matches lowest ask.
  - Sell order matches highest bid.
- **FIFO within same price level**
  - Older resting order matches before newer order.
- **TIF behavior**
  - `GTC`: unfilled limit remainder rests on book.
  - `IOC`: unfilled remainder is cancelled immediately.
  - `FOK`: executes only if full size is immediately fillable.

---

## Build & Run

```bash
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Run benchmark:

```bash
./build/Release/matching_engine_benchmark.exe
```

---

## Benchmark Snapshot (Local)

Latest run on this workspace:

- Core match-path:
  - `total_orders=200000`
  - `trades=100000`
  - `avg_trade=629.445 ns`
- Concurrent ingress + matching:
  - `producers=4`
  - `total_orders=20000`
  - `trades=10000`
  - `avg_trade=1571.99 ns`

Note: latency numbers vary by CPU, compiler, thermal state, and background load.

---

## Test Coverage

`tests/matching_engine_tests.cpp` validates:

- FIFO price-time priority
- Market-order partial fills
- Cancel and rejection paths
- Replace/modify flow
- IOC remainder cancellation
- FOK all-or-none behavior
- Exchange-style execution fields (`status`, `exec_id`, `sequence`, cumulative qty)
- Concurrent lock-free ingress behavior

---

## Roadmap Ideas

- Custom memory pools/slab allocators for tighter cache locality
- NUMA-aware sharding by symbol partitions
- Protocol adapter layer (FIX/ITCH style gateways)
- Persistent journaling + deterministic replay

