#include <session.hpp>

#include <charconv>
#include <cstdio>

#include <workload.hpp>

namespace {

// Client IDs for the user's orders: far above any the workload uses.
constexpr uint64_t kFirstManualId = 1'000'000'000;
constexpr std::size_t kRecentTrades = 14;
constexpr uint64_t kFnvOffset = 14695981039346656037ull;
constexpr uint64_t kFnvPrime = 1099511628211ull;

// The value of " key=value" in an engine output line (empty if absent).
std::string_view field(std::string_view line, std::string_view key) {
    for (std::size_t at = line.find(key); at != std::string_view::npos; at = line.find(key, at + 1)) {
        std::size_t equals = at + key.size();
        if (at > 0 && line[at - 1] == ' ' && equals < line.size() && line[equals] == '=') {
            return line.substr(equals + 1, line.find(' ', equals) - equals - 1);
        }
    }
    return {};
}

template <typename T = uint64_t>
T number(std::string_view line, std::string_view key) {
    std::string_view text = field(line, key);
    T value{};
    std::from_chars(text.data(), text.data() + text.size(), value);
    return value;
}

template <typename F>
void forEachLine(std::string_view text, F f) {
    while (!text.empty()) {
        std::size_t end = text.find('\n');
        f(text.substr(0, end));
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    }
}

// Only engine-format text goes through here: newlines are all that need escaping.
std::string quoted(std::string_view text) {
    std::string out = "\"";
    for (char c : text) {
        if (c == '\n') out += "\\n";
        else out += c;
    }
    return out + "\"";
}

// [[price, quantity, orders], ...], best price first.
template <typename Side>
std::string levelsJson(const Side& side, std::size_t limit) {
    std::string out = "[";
    for (const auto& [px, level] : side) {
        if (limit-- == 0) break;
        if (out.size() > 1) out += ",";
        out += "[" + std::to_string(px) + "," + std::to_string(level.qty) + "," +
               std::to_string(level.orders) + "]";
    }
    return out + "]";
}

}  // namespace

Session::Session(std::size_t requests) {
    WorkloadConfig config;
    config.requests = requests;
    workload = generateWorkload(config);
    reset();
}

void Session::reset() {
    engine = std::make_unique<Engine>();
    next = 0;
    orders.clear();
    bids.clear();
    asks.clear();
    manualOrders = accepted = rejected = trades = volume = 0;
    rejectReasons.clear();
    recentTrades.clear();
    fingerprint = kFnvOffset;
    bug = false;
    lastRequest.clear();
    lastReports.clear();
}

std::size_t Session::step(std::size_t n) {
    std::size_t done = 0;
    while (done < n && next < workload.size() && !bug) {
        send(workload[next++], false);
        ++done;
    }
    return done;
}

void Session::submit(bool buy, bool market, int64_t px, uint64_t qty) {
    if (bug) return;
    std::string line = "NEW clOrdId=" + std::to_string(kFirstManualId + manualOrders++) +
                       (buy ? " side=Buy" : " side=Sell") + (market ? " type=Market" : " type=Limit");
    if (!market) line += " px=" + std::to_string(px);
    line += " qty=" + std::to_string(qty);
    send(line, true);
}

void Session::send(std::string_view line, bool manual) {
    reports.clear();
    marketData.clear();
    bug = !engine->process(line, reports, marketData);

    for (unsigned char c : reports) fingerprint = (fingerprint ^ c) * kFnvPrime;
    forEachLine(reports, [&](std::string_view l) { onReport(l); });
    forEachLine(marketData, [&](std::string_view l) { onMarketData(l, manual); });
    lastRequest = line;
    lastReports = reports;
}

void Session::onReport(std::string_view line) {
    if (line.starts_with("ACCEPT")) {
        ++accepted;
    } else if (line.starts_with("REJECT")) {
        ++rejected;
        ++rejectReasons[std::string(field(line, "reason"))];
    }
}

void Session::onMarketData(std::string_view line, bool manual) {
    uint64_t id = number(line, "orderId");
    uint64_t qty = number(line, "qty");

    if (line.starts_with("ADD")) {
        Resting order{field(line, "side") == "Buy", number<int64_t>(line, "px"), qty};
        orders[id] = order;
        Level& level = order.buy ? bids[order.px] : asks[order.px];
        level.qty += qty;
        ++level.orders;
    } else if (line.starts_with("EXEC")) {
        const Resting& resting = orders.at(id);
        ++trades;
        volume += qty;
        recentTrades.push_front({number(line, "tradeId"), resting.px, qty, !resting.buy, manual});
        if (recentTrades.size() > kRecentTrades) recentTrades.pop_back();
        reduce(id, qty, qty == resting.qty);
    } else if (line.starts_with("MODIFY")) {
        // Same place in the queue, new ID. Priority is only kept when the size shrinks.
        Resting order = orders.at(id);
        reduce(id, order.qty - qty, false);
        order.qty = qty;
        orders.erase(id);
        orders[number(line, "newOrderId")] = order;
    } else if (line.starts_with("DELETE")) {
        reduce(id, orders.at(id).qty, true);
    }
}

// Take `qty` off a resting order and its price level; `leaves` = it's now gone.
void Session::reduce(uint64_t orderId, uint64_t qty, bool leaves) {
    auto order = orders.find(orderId);
    int64_t px = order->second.px;
    auto apply = [&](auto& side) {
        auto level = side.find(px);
        level->second.qty -= qty;
        if (leaves && --level->second.orders == 0) side.erase(level);
    };
    if (order->second.buy) apply(bids);
    else apply(asks);
    order->second.qty -= qty;
    if (leaves) orders.erase(order);
}

std::string Session::snapshot(std::size_t levels) const {
    auto num = [](const char* key, uint64_t v) {
        return "\"" + std::string(key) + "\":" + std::to_string(v) + ",";
    };

    std::string out = "{";
    out += num("processed", next) + num("total", workload.size()) + num("manual", manualOrders);
    out += num("accepted", accepted) + num("rejected", rejected);
    out += num("trades", trades) + num("volume", volume);
    out += num("resting", orders.size()) + num("bidLevels", bids.size()) + num("askLevels", asks.size());
    out += "\"bids\":" + levelsJson(bids, levels) + ",\"asks\":" + levelsJson(asks, levels);

    out += ",\"rejectReasons\":{";
    bool first = true;
    for (const auto& [reason, count] : rejectReasons) {
        out += (first ? "" : ",") + quoted(reason) + ":" + std::to_string(count);
        first = false;
    }
    out += "},\"recentTrades\":[";
    first = true;
    for (const Trade& t : recentTrades) {
        out += std::string(first ? "" : ",") + "{" + num("id", t.id) + "\"px\":" + std::to_string(t.px) + "," +
               num("qty", t.qty) + "\"buy\":" + (t.buyAggressor ? "true" : "false") +
               ",\"manual\":" + (t.manual ? "true" : "false") + "}";
        first = false;
    }
    char hash[17];
    std::snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(fingerprint));
    out += "],\"fingerprint\":" + quoted(hash) + ",\"bug\":" + (bug ? "true" : "false");
    out += ",\"lastRequest\":" + quoted(lastRequest) + ",\"lastReports\":" + quoted(lastReports) + "}";
    return out;
}
