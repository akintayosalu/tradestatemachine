// One visualizer session: the real Engine, fed one request at a time from the
// benchmark workload, plus orders typed in by the user.
//
// The engine is used only through its public API. The book on screen is rebuilt
// from the L3 market-data feed (docs/io_format.md), like any outside consumer.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <engine/engine.hpp>

class Session {
public:
    // `requests` workload lines (seed 42, the same lines `make bench` uses).
    explicit Session(std::size_t requests);

    // Fresh engine and empty book; the same workload again from the start.
    void reset();

    // Process up to `n` workload requests. Returns how many were processed:
    // fewer at the end of the workload or if the engine hits a Bug.
    std::size_t step(std::size_t n);

    // Send the user's own order to the engine now, between workload requests.
    // `px` is ignored for market orders. The engine does all validation.
    // Does nothing after a Bug.
    void submit(bool buy, bool market, int64_t px, uint64_t qty);

    // Everything the page shows, as JSON. At most `levels` price levels a side.
    std::string snapshot(std::size_t levels) const;

private:
    struct Resting { bool buy; int64_t px; uint64_t qty; };
    struct Level { uint64_t qty = 0; uint64_t orders = 0; };
    struct Trade { uint64_t id; int64_t px; uint64_t qty; bool buyAggressor; bool manual; };

    void send(std::string_view line, bool manual);
    void onReport(std::string_view line);
    void onMarketData(std::string_view line, bool manual);
    void reduce(uint64_t orderId, uint64_t qty, bool leaves);

    std::vector<std::string> workload;
    std::unique_ptr<Engine> engine;
    std::size_t next = 0;  // index of the next workload line

    std::unordered_map<uint64_t, Resting> orders;  // resting orders by internal ID
    std::map<int64_t, Level, std::greater<int64_t>> bids;
    std::map<int64_t, Level> asks;

    uint64_t manualOrders = 0;
    uint64_t accepted = 0, rejected = 0, trades = 0, volume = 0;
    std::map<std::string, uint64_t> rejectReasons;
    std::deque<Trade> recentTrades;  // newest first
    uint64_t fingerprint = 0;        // FNV-1a hash of every execution-report byte
    bool bug = false;

    std::string lastRequest, lastReports;
    std::string reports, marketData;  // buffers reused for every request
};
