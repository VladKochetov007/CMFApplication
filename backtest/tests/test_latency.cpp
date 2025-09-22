// SPDX-License-Identifier: MIT
#include "latency.hpp"
#include <cassert>
#include <iostream>

using namespace bt;

int main() {
    ConstLatency c(123);
    assert(c.sample_delay(0) == 123);

    LognormalLatency l(42, 5.0, 1.0, 10);
    auto d = l.sample_delay(0);
    assert(d >= 10);
    std::cout << "OK\n";
}


