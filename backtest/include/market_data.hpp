// SPDX-License-Identifier: MIT
// Lightweight CSV readers that infer L2 depth from header names.
// Designed for huge files: use streaming line-by-line parsing.
#pragma once

#include "types.hpp"
#include <fstream>
#include <string>
#include <vector>

namespace bt {

class CsvL2Reader {
public:
    explicit CsvL2Reader(const std::string& path);
    bool next(L2Snapshot& out);
    int levels() const { return depth; }
private:
    std::ifstream file;
    int depth{0};
    std::vector<int> askIdxPrice, askIdxAmount, bidIdxPrice, bidIdxAmount;
};

class CsvTradesReader {
public:
    explicit CsvTradesReader(const std::string& path);
    bool next(TradeEvent& out);
private:
    std::ifstream file;
};

} // namespace bt
