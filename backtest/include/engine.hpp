// SPDX-License-Identifier: MIT
// Discrete-event backtest engine. It merges three event streams:
// - L2 snapshots (book state),
// - trade prints (for cross acknowledgement),
// - scheduled order executions (latency-shifted).
// Matching is simplified but consistent: markets do VWAP; limits full-fill on cross.
#pragma once

#include "types.hpp"
#include "latency.hpp"
#include "market_data.hpp"
#include "order_book.hpp"
#include "metrics.hpp"
#include "logger.hpp"
#include <functional>
#include <memory>
#include <optional>
#include <queue>
#include <unordered_map>
#include <string>

namespace bt {

struct StrategyContext;

struct Strategy {
    virtual ~Strategy() = default;
    virtual void on_l2(const L2Snapshot& l2, StrategyContext& ctx) = 0;
    virtual void on_trade(const TradeEvent& t, StrategyContext& ctx) = 0;
};

struct StrategyContext {
    std::function<std::uint64_t(const Order&)> send_order;
    std::function<void(std::uint64_t)> cancel_order;
};

struct Event {
    TimestampNs ts{0};
    std::function<void()> fn;
    bool operator>(const Event& o) const { return ts > o.ts; }
};

class BacktestEngine {
public:
    BacktestEngine(std::unique_ptr<LatencyModel> latency,
                   std::unique_ptr<Strategy> strategy,
                   Fees fees = {});

    void set_l2_reader(std::unique_ptr<CsvL2Reader> r) { l2 = std::move(r); }
    void set_trades_reader(std::unique_ptr<CsvTradesReader> r) { trades = std::move(r); }

    void run();

    const std::vector<TradeRecord>& executions() const { return execs; }
    const Portfolio& portfolio() const { return pf; }
    const std::vector<double>& equity_series() const { return equity; }
    const std::vector<double>& unrealized_returns_series() const { return unrealized_rets; }
    const std::vector<double>& realized_returns_series() const { return realized_rets; }
    const std::vector<TimestampNs>& equity_ts_series() const { return equity_ts; }
    const std::vector<TimestampNs>& realized_ts_series() const { return realized_ts; }
    const std::vector<double>& mid_series() const { return mids; }
    double estimated_steps_per_year() const;

private:
    std::unique_ptr<LatencyModel> latency;
    std::unique_ptr<Strategy> strat;
    std::unique_ptr<CsvL2Reader> l2;
    std::unique_ptr<CsvTradesReader> trades;
    Fees fees;
    L2Snapshot lastBook{};
    std::priority_queue<Event, std::vector<Event>, std::greater<Event>> q;
    StrategyContext ctx;
    std::vector<TradeRecord> execs;
    std::uint64_t nextOrderId{1};
    Portfolio pf{};
    std::unordered_map<std::uint64_t, Order> liveOrders;
    std::vector<double> equity;
    std::vector<double> unrealized_rets;
    std::vector<double> realized_rets;
    std::vector<TimestampNs> equity_ts;
    std::vector<TimestampNs> realized_ts;
    std::vector<double> mids;
    double lastEquity{0.0};
    TimestampNs lastTs{-1};
    long double sumDtNs{0};
    std::size_t dtSamples{0};
    double returns_base{1.0};

    void schedule(TimestampNs when, std::function<void()> fn);
    std::uint64_t place_order(Order o);
    void cancel(std::uint64_t id);
    void apply_fill(const Order& o, const ExecReport& rep, bool isMaker);
    void recompute_equity(TimestampNs ts, double mid);
    void process_live_orders_on_l2();
    void process_live_orders_on_trade(const TradeEvent& t);
};

} // namespace bt
