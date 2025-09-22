// SPDX-License-Identifier: MIT
#include "order_book.hpp"
#include <cassert>
#include <iostream>

using namespace bt;

int main() {
    L2Snapshot s{}; s.ts = 1;
    s.asks = { {100.0, 5.0}, {101.0, 5.0} };
    s.bids = { {99.0, 5.0}, {98.0, 5.0} };

    Order mo{1, OrderType::Market, Side::Buy, 0.0, 3.0, 1};
    auto rep = OrderBookEngine::execute_market(mo, s);
    assert(rep.filled == 3.0);
    assert(rep.avgPrice == 100.0);

    Order mo2{2, OrderType::Market, Side::Buy, 0.0, 7.0, 1};
    rep = OrderBookEngine::execute_market(mo2, s);
    // 5@100 + 2@101 => vwap = (500+202)/7 = 100.285714...
    assert(rep.filled == 7.0);
    assert(std::abs(rep.avgPrice - ((500.0+202.0)/7.0)) < 1e-9);

    Order mo3{3, OrderType::Market, Side::Buy, 0.0, 20.0, 1};
    rep = OrderBookEngine::execute_market(mo3, s);
    // 10 available then extend at 101 for rest 10
    assert(rep.filled == 20.0);
    assert(std::abs(rep.avgPrice - ((5*100+5*101+10*101)/20.0)) < 1e-9);

    std::cout << "OK\n";
}


