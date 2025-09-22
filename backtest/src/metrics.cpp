// SPDX-License-Identifier: MIT
#include "metrics.hpp"

namespace bt {

double RealizedPnL::calculate() const {
    double pos = 0.0;
    double cash = 0.0;
    for (const auto& t : trades) {
        const double signedQty = (t.side == Side::Buy ? 1.0 : -1.0) * t.qty;
        cash -= signedQty * t.price;
        cash -= t.fee;
        pos += signedQty;
    }
    // Mark-to-market not included; realized pnl assumes flat at end
    return cash;
}

double Volume::calculate() const {
    double v = 0.0;
    for (const auto& t : trades) v += t.qty;
    return v;
}

static double mean(const std::vector<double>& v) {
    if (v.empty()) return 0.0;
    double s = 0.0; for (auto x : v) s += x; return s / v.size();
}

double SharpeAnnualized::calculate() const {
    if (rets.size() < 2) return 0.0;
    double m = mean(rets);
    double var = 0.0; for (auto x : rets) { double d = x - m; var += d*d; }
    var /= (rets.size()-1);
    if (var <= 0.0) return 0.0;
    double sr = m / std::sqrt(var);
    return sr * std::sqrt(stepsPerYear);
}

double SortinoAnnualized::calculate() const {
    if (rets.empty()) return 0.0;
    double m = mean(rets);
    double dvar = 0.0; int n=0; for (auto x : rets) { if (x < 0) { dvar += x*x; n++; } }
    if (n == 0) return 0.0;
    dvar /= n;
    double sortino = m / std::sqrt(dvar);
    return sortino * std::sqrt(stepsPerYear);
}

double AnnualReturn::calculate() const {
    double m = mean(rets);
    return m * stepsPerYear;
}

double MaxDrawdownPct::calculate() const {
    if (equity.empty()) return 0.0;
    double peak = equity.front();
    double mdd = 0.0;
    for (auto e : equity) {
        if (e > peak) peak = e;
        double dd = peak > 0.0 ? (peak - e) / peak : 0.0;
        if (dd > mdd) mdd = dd;
    }
    return mdd * 100.0;
}

} // namespace bt


