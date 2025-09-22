// SPDX-License-Identifier: MIT
#pragma once

#include "types.hpp"
#include <vector>
#include <cstdio>

namespace bt {

class OrderBookEngine {
public:
    static ExecReport execute_market(const Order& order, const L2Snapshot& book) {
        const bool isBuy = order.side == Side::Buy;
        const auto& levels = isBuy ? book.asks : book.bids;
        double toFill = order.amount;
        double cost = 0.0;
        double filled = 0.0;
        for (size_t i = 0; i < levels.size() && toFill > 0.0; ++i) {
            const double take = levels[i].amount >= toFill ? toFill : levels[i].amount;
            cost += take * levels[i].price;
            filled += take;
            toFill -= take;
        }
        if (toFill > 0.0 && !levels.empty()) {
            std::fprintf(stderr, "[warn] insufficient depth at %ld, extending at edge price\n", (long)book.ts);
            const double edgePrice = levels.back().price;
            cost += toFill * edgePrice;
            filled += toFill;
            toFill = 0.0;
        }
        ExecReport rep{order.id, filled, filled > 0.0 ? cost / filled : 0.0, book.ts};
        return rep;
    }

    static bool limit_crossed(const Order& order, const L2Snapshot& book) {
        if (order.type != OrderType::Limit) return false;
        if (order.side == Side::Buy) {
            if (book.asks.empty()) return false;
            return book.asks.front().price <= order.price;
        } else {
            if (book.bids.empty()) return false;
            return book.bids.front().price >= order.price;
        }
    }

    static ExecReport execute_limit_full_fill(const Order& order, const L2Snapshot& book) {
        ExecReport rep{order.id, order.amount, order.price, book.ts};
        return rep;
    }
};

} // namespace bt


