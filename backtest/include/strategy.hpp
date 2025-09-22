// SPDX-License-Identifier: MIT
#pragma once

// SPDX-License-Identifier: MIT
#pragma once

#include "types.hpp"
#include <functional>

namespace bt {

struct StrategyContext;

struct Strategy {
    virtual ~Strategy() = default;
    virtual void on_l2(const L2Snapshot& l2, StrategyContext& ctx) = 0;
    virtual void on_trade(const TradeEvent& t, StrategyContext& ctx) = 0;
};

} // namespace bt


