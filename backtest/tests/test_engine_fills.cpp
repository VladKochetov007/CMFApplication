// SPDX-License-Identifier: MIT
#include "engine.hpp"
#include <cassert>
#include <fstream>
#include <iostream>

using namespace bt;

static std::string write_l2_csv(const std::string& path) {
    std::ofstream f(path);
    f << ",local_timestamp,asks[0].price,asks[0].amount,bids[0].price,bids[0].amount\n";
    f << "0,1000,101,10,99,10\n";
    f << "1,2000,101,10,99,10\n";
    return path;
}

static std::string write_trades_csv(const std::string& path) {
    std::ofstream f(path);
    f << ",local_timestamp,side,price,amount\n";
    f << "0,1500,buy,101,1\n";
    return path;
}

struct TestStrat : Strategy {
    std::uint64_t id{0};
    void on_l2(const L2Snapshot& l2, StrategyContext& ctx) override {
        if (!id) {
            Order o{0, OrderType::Limit, Side::Buy, 101, 5, l2.ts};
            id = ctx.send_order(o);
        }
    }
    void on_trade(const TradeEvent&, StrategyContext&) override {}
};

int main() {
    std::string l2p = write_l2_csv("/tmp/l2_test.csv");
    std::string trp = write_trades_csv("/tmp/trades_test.csv");
    auto latency = std::make_unique<ConstLatency>(0);
    auto strat = std::make_unique<TestStrat>();
    BacktestEngine eng(std::move(latency), std::move(strat));
    eng.set_l2_reader(std::make_unique<CsvL2Reader>(l2p));
    eng.set_trades_reader(std::make_unique<CsvTradesReader>(trp));
    eng.run();
    const auto& ex = eng.executions();
    assert(!ex.empty());
    assert(ex.front().price == 101);
    assert(ex.front().qty == 5);
    std::cout << "OK\n";
}


