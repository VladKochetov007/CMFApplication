// SPDX-License-Identifier: MIT
// Latency models define how long it takes an order to reach the book.
// Use simple constant or lognormal delays; extend with your distribution.
#pragma once

#include "types.hpp"
#include <random>

namespace bt {

struct LatencyModel {
    virtual ~LatencyModel() = default;
    virtual TimestampNs sample_delay(TimestampNs now) = 0;
};

struct ConstLatency : LatencyModel {
    TimestampNs delay{0};
    explicit ConstLatency(TimestampNs d) : delay(d) {}
    TimestampNs sample_delay(TimestampNs) override { return delay; }
};

struct LognormalLatency : LatencyModel {
    std::mt19937_64 rng;
    std::lognormal_distribution<double> dist;
    TimestampNs minClamp{0};
    LognormalLatency(std::uint64_t seed, double m, double s, TimestampNs minClampNs = 0)
        : rng(seed), dist(m, s), minClamp(minClampNs) {}
    TimestampNs sample_delay(TimestampNs) override {
        const double v = dist(rng);
        const TimestampNs d = static_cast<TimestampNs>(v);
        return d < minClamp ? minClamp : d;
    }
};

} // namespace bt
