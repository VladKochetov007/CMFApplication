// SPDX-License-Identifier: MIT
#include "engine.hpp"
#include "metrics.hpp"
#include "logger.hpp"
#include <iostream>
#include <fstream>
#include <map>

using namespace bt;

struct TakerEvery100ms : Strategy {
    TimestampNs nextTs{0};
    bool buyNext{true};
    double qty{1000.0};
    void on_l2(const L2Snapshot& l2, StrategyContext& ctx) override {
        if (nextTs == 0) nextTs = l2.ts;
        if (l2.ts >= nextTs) {
            Order o{0, OrderType::Market, buyNext?Side::Buy:Side::Sell, 0.0, qty, l2.ts};
            ctx.send_order(o);
            buyNext = !buyNext;
            nextTs = l2.ts + 100'000'000; // 100 ms in ns
        }
    }
    void on_trade(const TradeEvent&, StrategyContext&) override {}
};

int main(int argc, char** argv) {
    std::string lob = argc>1? argv[1] : "lob.csv";
    std::string trades = argc>2? argv[2] : "trades.csv";
    Logger::set_path("taker_rebate.log");
    auto latency = std::make_unique<ConstLatency>(0);
    Fees fees; fees.maker = -0.00005; fees.taker = -0.0005; // taker rebate
    auto strat = std::make_unique<TakerEvery100ms>();
    BacktestEngine eng(std::move(latency), std::move(strat), fees);
    eng.set_l2_reader(std::make_unique<CsvL2Reader>(lob));
    eng.set_trades_reader(std::make_unique<CsvTradesReader>(trades));
    eng.run();

    const auto& execs = eng.executions();
    const auto& eq = eng.equity_series();
    const auto& ts = eng.equity_ts_series();
    const auto& mids = eng.mid_series();

    // Per-second cumulative PnL
    std::map<long long, double> eq_per_sec;
    for (size_t i=0;i<eq.size();++i) eq_per_sec[ (long long)(ts[i]/1'000'000'000LL) ] = eq[i];
    std::vector<std::pair<long long,double>> cum;
    double prev=0.0; bool has=false; double acc=0.0;
    for (auto& [sec,e]: eq_per_sec) { double d = has? (e - prev):0.0; prev=e; has=true; acc+=d; cum.emplace_back(sec, acc); }

    // Export PnL and price series
    {
        std::ofstream f("taker_pnl_per_sec.csv"); f << "second,cum_unrealized_pnl\n";
        for (auto& [s,v]: cum) f << s << "," << v << "\n";
    }
    {
        std::ofstream f("taker_price.csv"); f << "idx,mid\n";
        for (size_t i=0;i<mids.size();++i) f << i << "," << mids[i] << "\n";
    }

    // Simple overlay SVG
    if (!cum.empty() && mids.size()>1) {
        int W=1000, H=400, pad=10;
        double pmin=cum.front().second, pmax=cum.front().second;
        for (auto& kv: cum) { pmin=std::min(pmin,kv.second); pmax=std::max(pmax,kv.second);} if (pmin==pmax) pmax=pmin+1;
        double mmin=mids.front(), mmax=mids.front();
        for (auto v: mids) { mmin=std::min(mmin,v); mmax=std::max(mmax,v);} if (mmin==mmax) mmax=mmin+1;
        auto xmap=[&](size_t i){ return pad + (int)(i*(W-2*pad)/(double)(mids.size()-1)); };
        auto ymapP=[&](double y){ return H/2 - (int)((y - (pmin+pmax)/2.0)*(H-2*pad)/(pmax-pmin)); };
        auto ymapM=[&](double y){ return H - pad - (int)((y - mmin)*(H-2*pad)/(mmax-mmin)); };
        std::ofstream svg("taker_overlay.svg");
        svg << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\""<<W<<"\" height=\""<<H<<"\">\n";
        // price
        svg << "<polyline fill=\"none\" stroke=\"#888\" stroke-width=\"1\" points=\"";
        for (size_t i=0;i<mids.size();++i) svg << xmap(i) << "," << ymapM(mids[i]) << (i+1<mids.size()?" ":"\"");
        svg << "/>\n";
        // pnl (resampled to mids length)
        svg << "<polyline fill=\"none\" stroke=\"#1f77b4\" stroke-width=\"1.5\" points=\"";
        for (size_t i=0;i<mids.size();++i) {
            double s = (double)i/mids.size(); size_t idx = (size_t)(s * (cum.size()-1));
            svg << xmap(i) << "," << ymapP(cum[idx].second) << (i+1<mids.size()?" ":"\"");
        }
        svg << "/>\n</svg>\n";
    }

    double spY = eng.estimated_steps_per_year();
    // build simple realized equity from executions
    std::vector<double> realizedEq; realizedEq.reserve(execs.size()+1); realizedEq.push_back(0.0);
    for (const auto& e : execs) {
        double signedQty = (e.side==Side::Buy?1.0:-1.0) * e.qty;
        double cashChange = -signedQty * e.price - e.fee;
        realizedEq.push_back(realizedEq.back() + cashChange);
    }
    RealizedPnL realizedPnL(execs);

    SharpeAnnualized sharpeU(eng.unrealized_returns_series(), spY);
    SortinoAnnualized sortinoU(eng.unrealized_returns_series(), spY);
    AnnualReturn annU(eng.unrealized_returns_series(), spY);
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
