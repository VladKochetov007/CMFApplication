## HFT Backtest Framework (C++20)

Modular backtesting library for HFT-style strategies with:
- Time-discrete ns clock, pluggable latency models
- L2 market replay (dynamic depth via CSV header) + trades
- Realistic market execution (market VWAP across levels; limit full-fill on cross)
- Maker/taker fees and portfolio tracking
- Pluggable metrics (calculate())
- Event logging to .log

### Build & Test
```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build
```

### Quick Start (example strategy)
```
./build/example_stoikov lob.csv trades.csv
```
Prints metrics to stdout and writes events to `stoikov_mm.log`.

---

## Library Overview
Public headers reside in `backtest/include`.

- `types.hpp`: core types (`TimestampNs`, `Side`, `Order`, `ExecReport`, `Fees`, `Portfolio`, `L2Snapshot`, `TradeEvent`)
- `latency.hpp`: `LatencyModel` interface, `ConstLatency`, `LognormalLatency`
- `market_data.hpp`: `CsvL2Reader`, `CsvTradesReader` (dynamic depth via header)
- `order_book.hpp`: VWAP market execution, limit cross check, limit full-fill
- `metrics.hpp`: base `Metric` and built-ins (Volume, RealizedPnL, SharpeAnnualized, SortinoAnnualized, AnnualReturn, MaxDrawdownPct)
- `logger.hpp`: append-only file logger
- `engine.hpp`: `BacktestEngine` and `Strategy` interface

Key properties:
- Time is `int64_t` nanoseconds
- Latency applied to order send time: execution scheduled at `ts + delay`
- Limit orders: no partials. If best quote or trade crosses the limit, entire order is filled at limit price
- Market orders: VWAP across available L2 levels; if not enough depth, remaining volume filled at last available level price
- Fees: maker rebate (negative rate) increases PnL; taker fee decreases PnL
- Portfolio: `cash`, `position`; equity series Mark-to-Market on mid

---

## Market Data Format (CSV)

L2 snapshots: first two columns must be index and `local_timestamp` in ns. Depth is inferred from header labels; any depth≥1.
```
,local_timestamp,asks[0].price,asks[0].amount,bids[0].price,bids[0].amount,asks[1].price,asks[1].amount,...
```

Trades:
```
,local_timestamp,side,price,amount
```
Notes:
- No missing values expected; header names must match the patterns above
- Asks ascending, bids descending (as provided)

---

## Writing a Strategy
Implement `Strategy` and use `StrategyContext` to send/cancel orders.

```cpp
#include "engine.hpp"
using namespace bt;

struct MyStrat : Strategy {
  std::uint64_t lastBid{0}, lastAsk{0};
  void on_l2(const L2Snapshot& l2, StrategyContext& ctx) override {
    if (l2.asks.empty() || l2.bids.empty()) return;
    double mid = 0.5*(l2.asks.front().price + l2.bids.front().price);
    if (lastBid) ctx.cancel_order(lastBid);
    if (lastAsk) ctx.cancel_order(lastAsk);
    lastBid = ctx.send_order(Order{0, OrderType::Limit, Side::Buy,  mid-1e-6, 1000, l2.ts});
    lastAsk = ctx.send_order(Order{0, OrderType::Limit, Side::Sell, mid+1e-6, 1000, l2.ts});
  }
  void on_trade(const TradeEvent&, StrategyContext&) override {}
};

int main() {
  Logger::set_path("run.log");
  auto latency = std::make_unique<ConstLatency>(0);
  Fees fees; fees.maker = -0.00005; fees.taker = 0.0007;
  auto strat = std::make_unique<MyStrat>();
  BacktestEngine eng(std::move(latency), std::move(strat), fees);
  eng.set_l2_reader(std::make_unique<CsvL2Reader>("lob.csv"));
  eng.set_trades_reader(std::make_unique<CsvTradesReader>("trades.csv"));
  eng.run();
  // metrics
  const auto& execs = eng.executions();
  const auto& eq    = eng.equity_series();
  const auto& rets  = eng.returns_series();
  double spY = eng.estimated_steps_per_year();
  std::vector<std::unique_ptr<Metric>> ms;
  ms.emplace_back(new Volume(execs));
  ms.emplace_back(new RealizedPnL(execs));
  ms.emplace_back(new SharpeAnnualized(rets, spY));
  for (const auto& m : ms) std::cout << m->name() << ": " << m->calculate() << "\n";
}
```

### Logging
```
Logger::set_path("run.log");
// emits: ORDER_NEW id=..., ORDER_FILL id=... qty=... px=... maker|taker, ORDER_CANCEL id=...
```

---

## Extending Metrics
Metrics are plain objects with `calculate()` and any ctor params.

```cpp
struct HitRate : Metric {
  const std::vector<TradeRecord>& t;
  double threshold;
  HitRate(const std::vector<TradeRecord>& trades, double th)
    : t(trades), threshold(th) {}
  std::string name() const override { return "hit_rate"; }
  double calculate() const override {
    size_t ok=0, n=0; for (auto& x: t) { n++; if (x.price >= threshold) ok++; }
    return n ? double(ok)/n : 0.0;
  }
};
```

Built-ins:
- `Volume`, `RealizedPnL` (fee-aware)
- `SharpeAnnualized`, `SortinoAnnualized` (annualized using engine’s step estimator)
- `AnnualReturn` (using engine’s step estimator)
- `MaxDrawdownPct` (on equity series)

---

## Fees, Latency, Execution
- Fees: set `Fees{maker, taker}` on engine construction. Maker negative is rebate
- Latency: implement `LatencyModel` and pass to engine. Provided: `ConstLatency`, `LognormalLatency`
- Market order: VWAP across current L2 levels; if remaining size beyond last level → filled at last level price
- Limit order: full-fill on cross by best quote or by trade tick; no partial fill

---

## Dashboards (export series and use Python Polars)
Export executions/equity to CSV in your app:
```cpp
// after eng.run()
{
  std::ofstream f("executions.csv");
  f << "ts,side,qty,price,fee\n";
  for (auto& e: eng.executions())
    f << e.ts << "," << (e.side==Side::Buy?"buy":"sell") << "," << e.qty
      << "," << e.price << "," << e.fee << "\n";
}
{
  std::ofstream f("equity.csv");
  f << "idx,equity\n";
  const auto& eq = eng.equity_series();
  for (size_t i=0;i<eq.size();++i) f << i << "," << eq[i] << "\n";
}
```

Polars (Python) quick EDA:
```python
import polars as pl
eq = pl.read_csv("equity.csv")
eq = eq.with_columns((pl.col("equity").pct_change().fill_null(0)).alias("ret"))
stats = eq.select([
  pl.col("ret").mean().alias("mean"),
  pl.col("ret").std().alias("std"),
  (1 - (eq["equity"].cummax() - eq["equity"]) / eq["equity"].cummax()).min().alias("max_drawdown")
])
print(stats)
```

---

## Testing Strategies
Add small CSV fixtures on the fly and assert fills/metrics. See `backtest/tests/test_engine_fills.cpp` for a minimal example.

Steps:
1) Create test source in `backtest/tests/`
2) Add to `CMakeLists.txt` as an executable and `add_test(...)`
3) `ctest --test-dir build`

Example (limit full-fill on cross):
```cpp
// writes tiny L2/trades CSVs, places a limit buy at 101, asserts full fill on cross
// see: backtest/tests/test_engine_fills.cpp
```

---

## Example Provided
`example_stoikov`: basic stoikov-style MM with 0.005% maker rebate and zero latency.

Run:
```
./build/example_stoikov lob.csv trades.csv
```

---

## Notes
- Annualized metrics depend on step size; engine estimates steps/year from average ∆t of L2 ticks. For stable analytics, resample to a fixed grid before metrics
- Logging is append-only; rotate externally if needed


