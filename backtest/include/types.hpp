// SPDX-License-Identifier: MIT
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
    TimestampNs ts{0};
    std::vector<PriceLevel> asks; // ascending price
    std::vector<PriceLevel> bids; // descending price
};

struct TradeEvent {
    TimestampNs ts{0};
    Side side{Side::Buy};
    double price{0.0};
    double amount{0.0};
};

struct Order {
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
    double maker{-0.00005}; // -0.005% rebate makes cash increase on maker
    double taker{0.0007};
};

struct Portfolio {
    double cash{0.0};
    double position{0.0};
};

} // namespace bt


