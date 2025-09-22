// SPDX-License-Identifier: MIT
// Metrics operate on already prepared series. They do not mutate engine state.
#include "metrics.hpp"

namespace bt {

double RealizedPnL::calculate() const {
    double cash = 0.0;
    for (const auto& t : trades) {
        const double signedQty = (t.side == Side::Buy ? 1.0 : -1.0) * t.qty;
        cash -= signedQty * t.price;
        cash -= t.fee;
    }
    return cash; // assumes flat at end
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

static double stddev(const std::vector<double>& v) {
    if (v.size() < 2) return 0.0;
    double m = mean(v);
    double var = 0.0; for (auto x : v) { double d = x - m; var += d*d; }
    var /= (v.size()-1);
    return std::sqrt(var);
}

double SharpeAnnualized::calculate() const {
    if (rets.size() < 2) return 0.0;
    std::vector<double> r(rets.begin()+1, rets.end()); // drop first 0
    double m = mean(r);
    double sd = stddev(r);
    if (sd <= 0.0) return 0.0;
    double sr = m / sd;
    return sr * std::sqrt(stepsPerYear);
}

double SortinoAnnualized::calculate() const {
    if (rets.size() < 2) return 0.0;
    std::vector<double> r(rets.begin()+1, rets.end());
    double m = mean(r);
    double dvar = 0.0; int n=0; for (auto x : r) { if (x < 0) { dvar += x*x; n++; } }
    if (n == 0) return 0.0;
    dvar /= n;
    double sortino = m / std::sqrt(dvar);
    return sortino * std::sqrt(stepsPerYear);
}

double AnnualReturn::calculate() const {
    if (rets.size() < 2) return 0.0;
    std::vector<double> r(rets.begin()+1, rets.end());
    double m = mean(r);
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

double UnrealizedPnL::calculate() const {
    if (equity.empty()) return 0.0;
    return equity.back() - equity.front();
}

} // namespace bt
