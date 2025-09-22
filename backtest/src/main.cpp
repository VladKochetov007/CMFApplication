// SPDX-License-Identifier: MIT
#include "engine.hpp"
#include "metrics.hpp"
#include "logger.hpp"
#include <iostream>

using namespace bt;

int main(int argc, char** argv) {
    std::string lob = "backtest/data/lob.csv";
    std::string trades = "backtest/data/trades.csv";
    for (int i=1;i<argc;i++) {
        std::string a = argv[i];
        if (a == "--lob" && i+1<argc) lob = argv[++i];
        else if (a == "--trades" && i+1<argc) trades = argv[++i];
    }

    Logger::set_path("backtest_run.log");
    auto latency = std::make_unique<ConstLatency>(0);
    struct NullStrategy : Strategy { void on_l2(const L2Snapshot&, StrategyContext&) override {} void on_trade(const TradeEvent&, StrategyContext&) override {} };
    auto strat = std::make_unique<NullStrategy>();
    BacktestEngine eng(std::move(latency), std::move(strat));
    eng.set_l2_reader(std::make_unique<CsvL2Reader>(lob));
    eng.set_trades_reader(std::make_unique<CsvTradesReader>(trades));
    eng.run();

    const auto& execs = eng.executions();
    std::vector<std::unique_ptr<Metric>> ms;
    Volume vol(execs); RealizedPnL pnl(execs);
    ms.emplace_back(new Volume(execs));
    ms.emplace_back(new RealizedPnL(execs));
    for (const auto& m : ms) {
        std::cout << m->name() << ": " << m->calculate() << "\n";
    }
    return 0;
}


