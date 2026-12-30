# Order book visualizer

The real C++ engine, compiled to WebAssembly and driven by one HTML page. It
replays the benchmark's 1M-request workload (`bench/workload.cpp`, seed 42).

- **Run / Pause, Step, Reset:** play the workload, or step 1, 100 or 10,000 requests.
- **Place an order:** a limit or market order goes into the engine immediately.
- **Report:** appears when the workload finishes; can be downloaded as text.

## Run it

On a Mac, from the root of this repository (needs [Homebrew](https://brew.sh)):

```
brew install emscripten      # once: the C++ to WebAssembly compiler
make viz                     # build (the first time takes longer)
open build/viz/index.html    # open it in your browser; no server needed
```

Then, on the page:

1. Press **Run** to replay all 1M requests, or **Step** to go a few at a time.
2. Place your own order whenever you like; the result shows under **Execute**.
3. Read the report when the run finishes. **Reset** starts again.

After changing the engine or `viz/`, run `make viz` again and reload the page.
`make viz-check` compares the browser build with the native engine (needs node).

## Hosting

Live at <https://engine.akintayosalu.com>, on GitHub Pages. Every push to `main`
runs the tests and `make viz-check`, then publishes `index.html` and `engine.js`
if they pass (`.github/workflows/visualizer.yml`).

## How it works

| File | Role |
|---|---|
| `session.*` | feeds the engine, rebuilds the book from the market-data feed, keeps totals |
| `wasm.cpp` | the four functions the page calls |
| `index.html` | the page |
| `check.cpp`, `check.mjs` | `make viz-check` |

Speed in the browser is not the benchmark: it
includes rebuilding the book and drawing (see `docs/benchmarks.md` for that).
