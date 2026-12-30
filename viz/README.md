# Order book visualizer

The real C++ engine, compiled to WebAssembly and driven by one HTML page. It
replays the benchmark's 1M-request workload (`bench/workload.cpp`, seed 42).

- **Run / Pause, Step, Reset:** play the workload, or step 1, 100 or 10,000 requests.
- **Place an order:** a limit or market order goes into the engine immediately.
- **Report:** appears when the workload finishes; can be downloaded as text.

## Build

```
brew install emscripten      # once
make viz                     # then open build/viz/index.html (no server needed)
make viz-check               # compare with the native engine (needs node)
```

To host it, serve the two files `build/viz/index.html` and `build/viz/engine.js`
from any static host.

## How it works

| File | Role |
|---|---|
| `session.*` | feeds the engine, rebuilds the book from the market-data feed, keeps totals |
| `wasm.cpp` | the four functions the page calls |
| `index.html` | the page |
| `check.cpp`, `check.mjs` | `make viz-check` |

The engine code is unchanged. Speed in the browser is not the benchmark: it
includes rebuilding the book and drawing (see `docs/benchmarks.md` for that).
