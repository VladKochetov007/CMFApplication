// SPDX-License-Identifier: MIT
// Metrics are small, stateless calculators. Users can plug custom ones.
// Built-ins prefer unrealized series; realized variants are supported too.
#pragma once

#include "types.hpp"
#include <string>
#include <vector>
#include <cmath>

namespace bt {

struct Metric {
    virtual ~Metric() = default;
    virtual std::string name() const = 0;
    virtual double calculate() const = 0;
};

struct TradeRecord {
    TimestampNs ts{0};
    double qty{0.0};
    double price{0.0};
    Side side{Side::Buy};
    double fee{0.0};
};

struct RealizedPnL : Metric {
    const std::vector<TradeRecord>& trades;
    explicit RealizedPnL(const std::vector<TradeRecord>& t) : trades(t) {}
    std::string name() const override { return "realized_pnl"; }
    double calculate() const override;
};

struct Volume : Metric {
    const std::vector<TradeRecord>& trades;
    explicit Volume(const std::vector<TradeRecord>& t) : trades(t) {}
    std::string name() const override { return "volume"; }
    double calculate() const override;
};

struct SharpeAnnualized : Metric {
    const std::vector<double>& rets;
    double stepsPerYear{31'536'000.0};
    explicit SharpeAnnualized(const std::vector<double>& r, double spYear) : rets(r), stepsPerYear(spYear) {}
    std::string name() const override { return "sharpe_annualized"; }
    double calculate() const override;
};

struct SortinoAnnualized : Metric {
    const std::vector<double>& rets;
    double stepsPerYear{31'536'000.0};
    explicit SortinoAnnualized(const std::vector<double>& r, double spYear) : rets(r), stepsPerYear(spYear) {}
    std::string name() const override { return "sortino_annualized"; }
    double calculate() const override;
};

struct AnnualReturn : Metric {
    const std::vector<double>& rets;
    double stepsPerYear{31'536'000.0};
    explicit AnnualReturn(const std::vector<double>& r, double spYear) : rets(r), stepsPerYear(spYear) {}
    std::string name() const override { return "annual_return"; }
    double calculate() const override;
};

struct MaxDrawdownPct : Metric {
    const std::vector<double>& equity;
    explicit MaxDrawdownPct(const std::vector<double>& e) : equity(e) {}
    std::string name() const override { return "max_drawdown_pct"; }
    double calculate() const override;
};

struct UnrealizedPnL : Metric {
    const std::vector<double>& equity;
    explicit UnrealizedPnL(const std::vector<double>& e) : equity(e) {}
    std::string name() const override { return "unrealized_pnl"; }
    double calculate() const override;
};

} // namespace bt
