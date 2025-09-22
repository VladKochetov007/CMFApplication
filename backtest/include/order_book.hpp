// SPDX-License-Identifier: MIT
// Stateless execution helpers operating on an external L2 snapshot.
// The order book is not maintained internally to keep the engine modular.
#pragma once

#include "types.hpp"
#include <vector>

namespace bt {

class OrderBookEngine {
public:
    // VWAP over visible depth; if visible liquidity is insufficient,
    // assume an effectively infinite queue at the far edge (last level).
    // This models the "worst visible" execution for market orders on L2 data.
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
            const double edgePrice = levels.back().price;
            cost += toFill * edgePrice;
            filled += toFill;
            toFill = 0.0;
        }
        ExecReport rep{order.id, filled, filled > 0.0 ? cost / filled : 0.0, book.ts};
        return rep;
    }

    // Price-time priority simplified: we only check if best quote crosses
    // the limit. Partial fills are intentionally ignored for simplicity.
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

    // On a cross, assume the full order is filled at the limit price.
    // This over-approximates fill quantity but is consistent with the
    // "no partials" constraint to keep the engine deterministic.
    static ExecReport execute_limit_full_fill(const Order& order, const L2Snapshot& book) {
        ExecReport rep{order.id, order.amount, order.price, book.ts};
        return rep;
    }
};

} // namespace bt
