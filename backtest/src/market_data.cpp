// SPDX-License-Identifier: MIT
// CSV parsing is intentionally minimal: avoids full CSV libs to keep
// dependency surface small and performance predictable on huge files.
#include "market_data.hpp"
#include <sstream>

namespace bt {

static bool getline_stripped(std::ifstream& f, std::string& out) {
    if (!std::getline(f, out)) return false;
    while (!out.empty() && (out.back()=='\r' || out.back()=='\n')) out.pop_back();
    return true;
}

CsvL2Reader::CsvL2Reader(const std::string& path) : file(path) {
    std::string header; getline_stripped(file, header);
    // Parse header to detect dynamic depth by column names: asks[k].price, asks[k].amount, bids[k].price, bids[k].amount
    std::vector<std::string> cols;
    std::stringstream hs(header);
    std::string colname;
    while (std::getline(hs, colname, ',')) cols.push_back(colname);
    // find timestamp column index and levels
    askIdxPrice.clear(); askIdxAmount.clear(); bidIdxPrice.clear(); bidIdxAmount.clear();
    for (size_t i=0;i<cols.size();++i) {
        const std::string& col = cols[i];
        if (col.rfind("asks[",0)==0 && col.find("]")!=std::string::npos) {
            auto p = col.find("]");
            int k = std::stoi(col.substr(5, p-5));
            if (col.find("price")!=std::string::npos) {
                if ((int)askIdxPrice.size() <= k) askIdxPrice.resize(k+1,-1);
                askIdxPrice[k] = (int)i;
            } else if (col.find("amount")!=std::string::npos) {
                if ((int)askIdxAmount.size() <= k) askIdxAmount.resize(k+1,-1);
                askIdxAmount[k] = (int)i;
            }
        } else if (col.rfind("bids[",0)==0 && col.find("]")!=std::string::npos) {
            auto p = col.find("]");
            int k = std::stoi(col.substr(5, p-5));
            if (col.find("price")!=std::string::npos) {
                if ((int)bidIdxPrice.size() <= k) bidIdxPrice.resize(k+1,-1);
                bidIdxPrice[k] = (int)i;
            } else if (col.find("amount")!=std::string::npos) {
                if ((int)bidIdxAmount.size() <= k) bidIdxAmount.resize(k+1,-1);
                bidIdxAmount[k] = (int)i;
            }
        }
    }
    int asz = (int)askIdxPrice.size();
    int aaz = (int)askIdxAmount.size();
    int bsz = (int)bidIdxPrice.size();
    int baz = (int)bidIdxAmount.size();
    depth = std::min(std::min(asz,aaz), std::min(bsz,baz));
}

bool CsvL2Reader::next(L2Snapshot& out) {
    std::string line;
    if (!getline_stripped(file, line)) return false;
    std::vector<std::string> cells; cells.reserve(2+4*depth);
    std::stringstream ss(line);
    std::string cell;
    while (std::getline(ss, cell, ',')) cells.push_back(cell);
    // cells[0] index, cells[1] local_timestamp
    out.ts = static_cast<TimestampNs>(std::stoll(cells[1]));
    out.asks.clear(); out.bids.clear();
    for (int k=0;k<depth;k++) {
        double ap = std::stod(cells[askIdxPrice[k]]);
        double aa = std::stod(cells[askIdxAmount[k]]);
        double bp = std::stod(cells[bidIdxPrice[k]]);
        double ba = std::stod(cells[bidIdxAmount[k]]);
        out.asks.push_back({ap, aa});
        out.bids.push_back({bp, ba});
    }
    return true;
}

CsvTradesReader::CsvTradesReader(const std::string& path) : file(path) {
    std::string header; getline_stripped(file, header);
}

bool CsvTradesReader::next(TradeEvent& out) {
    std::string line;
    if (!getline_stripped(file, line)) return false;
    std::stringstream ss(line);
    std::string cell;
    std::getline(ss, cell, ','); // index
    std::getline(ss, cell, ','); out.ts = static_cast<TimestampNs>(std::stoll(cell));
    std::getline(ss, cell, ','); out.side = (cell=="buy"? Side::Buy : Side::Sell);
    std::getline(ss, cell, ','); out.price = std::stod(cell);
    std::getline(ss, cell, ','); out.amount = std::stod(cell);
    return true;
}

} // namespace bt
