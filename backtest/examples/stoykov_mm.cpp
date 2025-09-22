// SPDX-License-Identifier: MIT
#include "engine.hpp"
#include "metrics.hpp"
#include "logger.hpp"
#include <iostream>
#include <cmath>

using namespace bt;

struct StoykovMM : Strategy {
    double baseQty{1000.0};
    double k{1.5};
    double alpha{0.5};
    std::uint64_t bidId{0}, askId{0};
    void on_l2(const L2Snapshot& l2, StrategyContext& ctx) override {
        if (l2.asks.empty() || l2.bids.empty()) return;
        const double bestAsk = l2.asks.front().price;
        const double bestBid = l2.bids.front().price;
        const double mid = 0.5*(bestAsk + bestBid);
        const double spread = bestAsk - bestBid;
        const double quotedSpread = std::max(spread, alpha*spread + k*1e-6);
        const double qBid = mid - quotedSpread*0.5;
        const double qAsk = mid + quotedSpread*0.5;
        if (bidId) ctx.cancel_order(bidId);
        if (askId) ctx.cancel_order(askId);
        Order ob{0, OrderType::Limit, Side::Buy, qBid, baseQty, l2.ts};
        Order oa{0, OrderType::Limit, Side::Sell, qAsk, baseQty, l2.ts};
        bidId = ctx.send_order(ob);
        askId = ctx.send_order(oa);
    }
    void on_trade(const TradeEvent&, StrategyContext&) override {}
};

int main(int argc, char** argv) {
    std::string lob = argc>1? argv[1] : "lob.csv";
    std::string trades = argc>2? argv[2] : "trades.csv";
    Logger::set_path("stoykov_mm.log");
    auto latency = std::make_unique<ConstLatency>(0);
    Fees fees; fees.maker = -0.00005; fees.taker = 0.0007;
    auto strat = std::make_unique<StoykovMM>();
    BacktestEngine eng(std::move(latency), std::move(strat), fees);
    eng.set_l2_reader(std::make_unique<CsvL2Reader>(lob));
    eng.set_trades_reader(std::make_unique<CsvTradesReader>(trades));
    eng.run();

    const auto& execs = eng.executions();
    const auto& eq = eng.equity_series();
    const auto& rets = eng.returns_series();
    double stepsPerYear = eng.estimated_steps_per_year();
    std::vector<std::unique_ptr<Metric>> ms;
    ms.emplace_back(new Volume(execs));
    ms.emplace_back(new RealizedPnL(execs));
    ms.emplace_back(new SharpeAnnualized(rets, stepsPerYear));
    ms.emplace_back(new SortinoAnnualized(rets, stepsPerYear));
    ms.emplace_back(new AnnualReturn(rets, stepsPerYear));
    ms.emplace_back(new MaxDrawdownPct(eq));
    for (const auto& m : ms) std::cout << m->name() << ": " << m->calculate() << "\n";
}
