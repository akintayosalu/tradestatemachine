// The four calls the page makes (viz/index.html), compiled to WebAssembly.
#include <memory>
#include <string>

#include <emscripten/emscripten.h>

#include <session.hpp>

static std::unique_ptr<Session> session;

extern "C" {

// The first call sets the workload size; later ones replay the same workload.
EMSCRIPTEN_KEEPALIVE void viz_reset(int requests) {
    if (session) session->reset();
    else session = std::make_unique<Session>(static_cast<std::size_t>(requests));
}

EMSCRIPTEN_KEEPALIVE int viz_step(int n) {
    return static_cast<int>(session->step(static_cast<std::size_t>(n)));
}

// Numbers arrive as doubles: exact for every whole number the page allows.
EMSCRIPTEN_KEEPALIVE void viz_submit(int buy, int market, double px, double qty) {
    session->submit(buy != 0, market != 0, static_cast<int64_t>(px), static_cast<uint64_t>(qty));
}

// The returned text is valid until the next call.
EMSCRIPTEN_KEEPALIVE const char* viz_snapshot(int levels) {
    static std::string json;
    json = session->snapshot(static_cast<std::size_t>(levels));
    return json.c_str();
}

}  // extern "C"
