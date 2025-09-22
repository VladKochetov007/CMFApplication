// SPDX-License-Identifier: MIT
// Event loop selects earliest of (L2, trade, scheduled exec).
// Strategies react to L2/trades; fills are applied via delayed callbacks.
#include "engine.hpp"
#include <limits>

namespace bt {

BacktestEngine::BacktestEngine(std::unique_ptr<LatencyModel> latency_,
                               std::unique_ptr<Strategy> strategy_,
                               Fees fees_)
    : latency(std::move(latency_)), strat(std::move(strategy_)), fees(fees_) {
    ctx.send_order = [this](const Order& o) { return place_order(o); };
    ctx.cancel_order = [this](std::uint64_t id) { cancel(id); };
}

void BacktestEngine::schedule(TimestampNs when, std::function<void()> fn) {
    q.push(Event{when, std::move(fn)});
}

std::uint64_t BacktestEngine::place_order(Order o) {
    if (o.id == 0) o.id = nextOrderId++;
    const TimestampNs d = latency ? latency->sample_delay(o.ts) : 0;
    const TimestampNs execTs = o.ts + d;
    liveOrders[o.id] = o;
    Logger::log(std::string("ORDER_NEW ") +
                "id=" + std::to_string(o.id) +
                " ts=" + std::to_string(o.ts) +
                " side=" + (o.side==Side::Buy?"buy":"sell") +
                " type=" + (o.type==OrderType::Limit?"limit":"market") +
                " px=" + std::to_string(o.price) +
                " qty=" + std::to_string(o.amount));
    schedule(execTs, [this, o]() {
        if (!liveOrders.count(o.id)) return; // cancelled
        ExecReport rep{};
        bool isMaker = false;
        if (o.type == OrderType::Market) {
            rep = OrderBookEngine::execute_market(o, lastBook);
            isMaker = false;
        } else if (OrderBookEngine::limit_crossed(o, lastBook)) {
            rep = OrderBookEngine::execute_limit_full_fill(o, lastBook);
            isMaker = true;
        } else {
            return; // not crossed
        }
        if (rep.filled > 0.0) {
            apply_fill(o, rep, isMaker);
            liveOrders.erase(o.id);
        }
    });
    return o.id;
}

void BacktestEngine::run() {
    L2Snapshot s{}; TradeEvent t{};
    bool hasL2 = l2 && l2->next(s);
    bool hasT = trades && trades->next(t);

    while (hasL2 || hasT || !q.empty()) {
        TimestampNs nextDataTs = std::numeric_limits<TimestampNs>::max();
        enum { NONE, L2, TRADE } which = NONE;
        if (hasL2 && s.ts < nextDataTs) { nextDataTs = s.ts; which = L2; }
        if (hasT && t.ts < nextDataTs) { nextDataTs = t.ts; which = TRADE; }
        if (!q.empty() && q.top().ts <= nextDataTs) {
            auto ev = q.top(); q.pop();
            ev.fn();
            continue;
        }
        if (which == L2) {
            lastBook = s;
            process_live_orders_on_l2();
            strat->on_l2(s, ctx);
            if (!s.asks.empty() && !s.bids.empty()) {
                double mid = 0.5*(s.asks.front().price + s.bids.front().price);
                if (mids.empty() || mid != mids.back()) mids.push_back(mid);
                recompute_equity(s.ts, mid);
            }
            hasL2 = l2->next(s);
        } else if (which == TRADE) {
            process_live_orders_on_trade(t);
            strat->on_trade(t, ctx);
            hasT = trades->next(t);
        } else {
            if (!q.empty()) { auto ev = q.top(); q.pop(); ev.fn(); }
            else break;
        }
    }
}

void BacktestEngine::cancel(std::uint64_t id) {
    if (liveOrders.erase(id)) {
        Logger::log("ORDER_CANCEL id=" + std::to_string(id));
    }
}

void BacktestEngine::apply_fill(const Order& o, const ExecReport& rep, bool isMaker) {
    const double notional = rep.avgPrice * rep.filled;
    const double feeRate = isMaker ? fees.maker : fees.taker;
    const double fee = notional * feeRate;
    execs.push_back(TradeRecord{rep.ts, rep.filled, rep.avgPrice, o.side, fee});
    const double signedQty = (o.side == Side::Buy ? 1.0 : -1.0) * rep.filled;
    pf.cash -= signedQty * rep.avgPrice; // buy decreases cash
    pf.cash -= fee; // pay taker or receive maker rebate (negative rate)
    pf.position += signedQty;
    // realized return using constant baseline to keep sign aligned with cumulative PnL
    if (returns_base == 0.0) returns_base = 1.0;
    realized_rets.push_back((- signedQty * rep.avgPrice - fee) / returns_base);
    realized_ts.push_back(rep.ts);
    Logger::log(std::string("ORDER_FILL ") +
                "id=" + std::to_string(o.id) +
                " ts=" + std::to_string(rep.ts) +
                " side=" + (o.side==Side::Buy?"buy":"sell") +
                " type=" + (o.type==OrderType::Limit?"limit":"market") +
                " px=" + std::to_string(rep.avgPrice) +
                " qty=" + std::to_string(rep.filled) +
                (isMaker?" maker":" taker"));
}

void BacktestEngine::recompute_equity(TimestampNs ts, double mid) {
    const double eq = pf.cash + pf.position * mid;
    if (equity.empty()) {
        equity.push_back(eq);
        equity_ts.push_back(ts);
        lastEquity = eq;
        returns_base = (eq != 0.0 ? std::abs(eq) : 1.0);
        unrealized_rets.push_back(0.0);
        lastTs = ts;
    } else {
        if (lastTs >= 0 && ts > lastTs) { sumDtNs += (long double)(ts - lastTs); dtSamples++; lastTs = ts; }
        if (returns_base == 0.0) returns_base = 1.0;
        double r = (eq - lastEquity) / returns_base;
        unrealized_rets.push_back(r);
        equity.push_back(eq);
        equity_ts.push_back(ts);
        lastEquity = eq;
    }
}

double BacktestEngine::estimated_steps_per_year() const {
    if (dtSamples == 0 || sumDtNs <= 0) return 31'536'000.0; // fallback seconds per year
    long double avgNs = sumDtNs / dtSamples;
    long double steps = (31536000.0L * 1'000'000'000.0L) / avgNs;
    return (double)steps;
}

void BacktestEngine::process_live_orders_on_l2() {
    if (liveOrders.empty()) return;
    std::vector<std::uint64_t> toErase;
    for (const auto& [id, o] : liveOrders) {
        if (o.type == OrderType::Limit && OrderBookEngine::limit_crossed(o, lastBook)) {
            ExecReport rep = OrderBookEngine::execute_limit_full_fill(o, lastBook);
            apply_fill(o, rep, true);
            toErase.push_back(id);
        }
    }
    for (auto id : toErase) liveOrders.erase(id);
}

void BacktestEngine::process_live_orders_on_trade(const TradeEvent& t) {
    if (liveOrders.empty()) return;
    std::vector<std::uint64_t> toErase;
    for (const auto& [id, o] : liveOrders) {
        if (o.type != OrderType::Limit) continue;
        if (o.side == Side::Buy && t.price <= o.price) {
            ExecReport rep = OrderBookEngine::execute_limit_full_fill(o, lastBook);
            apply_fill(o, rep, true);
            toErase.push_back(id);
        } else if (o.side == Side::Sell && t.price >= o.price) {
            ExecReport rep = OrderBookEngine::execute_limit_full_fill(o, lastBook);
            apply_fill(o, rep, true);
            toErase.push_back(id);
        }
    }
    for (auto id : toErase) liveOrders.erase(id);
}

} // namespace bt
