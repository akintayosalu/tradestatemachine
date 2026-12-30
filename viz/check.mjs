// The WebAssembly build must end the full run in exactly the state the native
// build does (native.json, written by viz/check.cpp).
import { createRequire } from "node:module";
import { readFileSync } from "node:fs";
import { resolve } from "node:path";

const dir = resolve(process.argv[2]);
const engine = await createRequire(import.meta.url)(dir + "/engine.js")();
engine.ccall("viz_reset", null, ["number"], [1_000_000]);

const start = performance.now();
while (engine.ccall("viz_step", "number", ["number"], [5000]) > 0) {}
const ms = performance.now() - start;

const wasm = engine.ccall("viz_snapshot", "string", ["number"], [100000]);
const same = wasm === readFileSync(dir + "/native.json", "utf8").trim();
console.log(`[${same ? " ok " : "FAIL"}] WebAssembly ends in the same state as native (1M requests in ${ms.toFixed(0)} ms)`);
process.exit(same ? 0 : 1);
