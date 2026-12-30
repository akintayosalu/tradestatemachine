// Native check of the visualizer's session layer (make viz-check).
//
// The reference is the plain engine: runLog on the same workload, with its
// execution reports tallied independently of the market-data feed Session uses.
// Prints the final snapshot, which viz/check.mjs compares with WebAssembly's.
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <map>
#include <sstream>

#include <session.hpp>
#include <workload.hpp>

static void check(bool ok, const char* what) {
    std::fprintf(stderr, "[%s] %s\n", ok ? " ok " : "FAIL", what);
    if (!ok) std::exit(1);
}

static bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

int main() {
    WorkloadConfig config;  // 1M requests, seed 42

    std::string input;
    struct Sent { std::string side; std::string px; };
    std::map<std::string, Sent> sent;  // client ID -> side and price
    for (const std::string& line : generateWorkload(config)) {
        input += line + "\n";
        std::istringstream words(line);
        std::string kind, word;
        words >> kind;
        std::map<std::string, std::string> f;
        while (words >> word) f[word.substr(0, word.find('='))] = word.substr(word.find('=') + 1);
        if (kind == "NEW") sent[f["clOrdId"]] = {f["side"], f["px"]};
        if (kind == "REPLACE") sent[f["clOrdId"]] = {sent[f["origClOrdId"]].side, f["px"]};
    }
    RunResult run = runLog(input);

    uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : run.output) hash = (hash ^ c) * 1099511628211ull;
    char hex[17];
    std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(hash));

    uint64_t trades = 0, volume = 0;
    std::map<std::string, uint64_t> live;  // client ID -> remaining
    std::istringstream lines(run.output);
    for (std::string line; std::getline(lines, line);) {
        // Both TRADE and STATE end with the number needed (qty / remaining).
        uint64_t last = std::strtoull(line.c_str() + line.rfind('=') + 1, nullptr, 10);
        if (line.starts_with("TRADE")) {
            ++trades;
            volume += last;
        } else if (line.starts_with("STATE")) {
            std::string id = line.substr(14, line.find(' ', 14) - 14);
            if (contains(line, "state=New ") || contains(line, "state=PartiallyFilled ")) live[id] = last;
            else live.erase(id);
        }
    }

    std::map<int64_t, std::pair<uint64_t, uint64_t>> bids, asks;  // price -> quantity, orders
    for (const auto& [id, remaining] : live) {
        const Sent& s = sent.at(id);
        auto& level = (s.side == "Buy" ? bids : asks)[std::stoll(s.px)];
        level.first += remaining;
        ++level.second;
    }
    auto append = [](std::string& text, const auto& level) {
        if (!text.empty()) text += ",";
        text += "[" + std::to_string(level.first) + "," + std::to_string(level.second.first) + "," +
                std::to_string(level.second.second) + "]";
    };
    std::string bidText, askText;
    for (auto it = bids.rbegin(); it != bids.rend(); ++it) append(bidText, *it);
    for (const auto& level : asks) append(askText, level);

    constexpr std::size_t kAll = 100000;
    Session session(config.requests);
    session.step(config.requests);
    std::string once = session.snapshot(kAll);
    check(contains(once, "\"fingerprint\":\"" + std::string(hex) + "\""), "same report bytes as runLog");
    check(contains(once, "\"trades\":" + std::to_string(trades) + ",\"volume\":" + std::to_string(volume) + ","),
          "same trades and volume as the reports");
    check(!live.empty() && contains(once, "\"bids\":[" + bidText + "],\"asks\":[" + askText + "],"),
          "book from the feed == book from the reports");

    session.reset();
    for (std::size_t n = 1; session.step(n) > 0; n = n * 7 % 1009 + 1) {}
    check(session.snapshot(kAll) == once, "reset + mixed step sizes end in the same state");

    session.reset();
    session.step(1000);
    session.submit(true, true, 0, 1'000'000);
    check(contains(session.snapshot(kAll), "\"asks\":[]"), "big manual market buy empties the asks");
    session.submit(false, false, 20000, 7);
    check(contains(session.snapshot(kAll), "\"asks\":[[20000,7,1]]"), "manual limit sell rests in the book");
    session.submit(true, false, 0, 5);
    check(contains(session.snapshot(kAll), "\"InvalidPrice\":1"), "engine rejects a manual order at price 0");

    std::cout << once << "\n";
}
