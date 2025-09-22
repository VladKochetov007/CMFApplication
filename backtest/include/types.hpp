// SPDX-License-Identifier: MIT
// Domain types used across the backtest engine.
// Keep these plain and serializable so users can plug their own IO/parsers.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bt {

using TimestampNs = std::int64_t;

enum class Side { Buy, Sell };
enum class OrderType { Market, Limit };

struct PriceLevel {
    double price{0.0};
    double amount{0.0};
};

struct L2Snapshot {
    // Asks must be ascending by price; bids descending by price.
    // The engine relies on this ordering for matching and cross checks.
    TimestampNs ts{0};
    std::vector<PriceLevel> asks; // ascending
    std::vector<PriceLevel> bids; // descending
};

struct TradeEvent {
    TimestampNs ts{0};
    Side side{Side::Buy};
    double price{0.0};
    double amount{0.0};
};

struct Order {
    // For limits: price is the user quote; for markets: price is ignored.
    std::uint64_t id{0};
    OrderType type{OrderType::Market};
    Side side{Side::Buy};
    double price{0.0};
    double amount{0.0};
    TimestampNs ts{0};
};

struct ExecReport {
    std::uint64_t orderId{0};
    double filled{0.0};
    double avgPrice{0.0};
    TimestampNs ts{0};
};

struct Fees {
    // Rates are expressed as fraction of notional. Negative maker implies rebate.
    double maker{-0.00005};
    double taker{0.0007};
};

struct Portfolio {
    // Cash and position in base currency. Equity is derived as cash + pos*mid.
    double cash{0.0};
    double position{0.0};
};

} // namespace bt
