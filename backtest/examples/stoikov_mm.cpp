// SPDX-License-Identifier: MIT
#include "engine.hpp"
#include "metrics.hpp"
#include "logger.hpp"
#include <iostream>
#include <cmath>
#include <fstream>
#include <map>

using namespace bt;

struct StoikovMM : Strategy {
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

        Order ob{0, OrderType::Limit, Side::Buy, qBid, baseQty, l2.ts}  ;
        Order oa{0, OrderType::Limit, Side::Sell, qAsk, baseQty, l2.ts};

        bidId = ctx.send_order(ob);
        askId = ctx.send_order(oa);
    }
    void on_trade(const TradeEvent&, StrategyContext&) override {}
};

int main(int argc, char** argv) {
    std::string lob = argc>1? argv[1] : "lob.csv";
    std::string trades = argc>2? argv[2] : "trades.csv";
    
    Logger::set_path("stoikov_mm.log");
    auto latency = std::make_unique<ConstLatency>(0);
    Fees fees; fees.maker = -0.00005; fees.taker = 0.0007;
    auto strat = std::make_unique<StoikovMM>();
    BacktestEngine eng(std::move(latency), std::move(strat), fees);
    eng.set_l2_reader(std::make_unique<CsvL2Reader>(lob));
    eng.set_trades_reader(std::make_unique<CsvTradesReader>(trades));
    eng.run();

    const auto& execs = eng.executions();
    const auto& eq = eng.equity_series();
    const auto& rets = eng.unrealized_returns_series();
    const auto& ts = eng.equity_ts_series();
    // Export executions
    {
        std::ofstream f("executions.csv");
        f << "ts,side,qty,price,fee\n";
        for (auto& e : execs) f << e.ts << "," << (e.side==Side::Buy?"buy":"sell") << "," << e.qty << "," << e.price << "," << e.fee << "\n";
    }
    // Export equity samples
    {
        std::ofstream f("equity.csv");
        f << "ts,equity\n";
        for (size_t i=0;i<eq.size();++i) f << ts[i] << "," << eq[i] << "\n";
    }
    // Per-second PnL CSV
    std::map<long long, double> eq_per_sec; // second -> last equity in that second
    for (size_t i=0;i<eq.size();++i) {
        long long sec = static_cast<long long>(ts[i] / 1'000'000'000LL);
        eq_per_sec[sec] = eq[i];
    }
    std::vector<std::pair<long long,double>> pnl_per_sec;
    pnl_per_sec.reserve(eq_per_sec.size());
    double prev_eq = 0.0; bool has_prev=false;
    for (auto& [sec, e] : eq_per_sec) {
        double pnl = has_prev ? (e - prev_eq) : 0.0;
        pnl_per_sec.emplace_back(sec, pnl);
        prev_eq = e; has_prev = true;
    }
    // cumulative sum
    double acc = 0.0;
    for (auto& kv : pnl_per_sec) { acc += kv.second; kv.second = acc; }
    {
        std::ofstream f("pnl_per_sec.csv");
        f << "second,cum_unrealized_pnl\n";
        for (auto& [sec,p] : pnl_per_sec) f << sec << "," << p << "\n";
    }
    // Simple SVG plot of per-second PnL
    if (!pnl_per_sec.empty()) {
        const int W = 1000, H = 300; const int pad=10;
        double ymin=0.0, ymax=0.0;
        for (auto& kv : pnl_per_sec) { ymin = std::min(ymin, kv.second); ymax = std::max(ymax, kv.second); }
        if (ymin == ymax) { ymax = ymin + 1.0; }
        auto ymap = [&](double y){ return (int)(H - pad - (y - ymin) * (H-2*pad) / (ymax - ymin)); };
        auto xmap = [&](size_t i){ return (int)(pad + i * (W-2*pad) / std::max<size_t>(1, pnl_per_sec.size()-1)); };
        std::ofstream svg("pnl_per_sec.svg");
        svg << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\""<<W<<"\" height=\""<<H<<"\">\n";
        svg << "<polyline fill=\"none\" stroke=\"#1f77b4\" stroke-width=\"1\" points=\"";
        for (size_t i=0;i<pnl_per_sec.size();++i) {
            int x = xmap(i); int y = ymap(pnl_per_sec[i].second);
            svg << x << "," << y << (i+1<pnl_per_sec.size()?" ":"\"");
        }
        svg << "/>\n</svg>\n";
    }
    double spY = eng.estimated_steps_per_year();
    // realized equity as cumulative cash flow from executions
    std::vector<double> realizedEq; realizedEq.reserve(execs.size()+1); realizedEq.push_back(0.0);
    for (const auto& e : execs) {
        double signedQty = (e.side==Side::Buy?1.0:-1.0) * e.qty;
        double cashChange = -signedQty * e.price - e.fee;
        realizedEq.push_back(realizedEq.back() + cashChange);
    }
    RealizedPnL realizedPnL(execs);

    SharpeAnnualized sharpeU(rets, spY);
    SortinoAnnualized sortinoU(rets, spY);
    AnnualReturn annU(rets, spY);
    MaxDrawdownPct mddU(eq);
    UnrealizedPnL uPnL(eq);

    SharpeAnnualized sharpeR(eng.realized_returns_series(), spY);
    SortinoAnnualized sortinoR(eng.realized_returns_series(), spY);
    AnnualReturn annR(eng.realized_returns_series(), spY);
    MaxDrawdownPct mddR(realizedEq);

    std::cout << "metric,unrealized,realized\n";
    std::cout << "volume," << Volume(execs).calculate() << "," << Volume(execs).calculate() << "\n";
    std::cout << "pnl," << uPnL.calculate() << "," << realizedPnL.calculate() << "\n";
    std::cout << "sharpe," << sharpeU.calculate() << "," << sharpeR.calculate() << "\n";
    std::cout << "sortino," << sortinoU.calculate() << "," << sortinoR.calculate() << "\n";
    std::cout << "annual_return," << annU.calculate() << "," << annR.calculate() << "\n";
    std::cout << "max_drawdown_pct," << mddU.calculate() << "," << mddR.calculate() << "\n";
}
