import { parentPort, workerData } from "node:worker_threads";
import fs from "node:fs";
import { verifySeventeen, puzzleToString } from "./solver.js";

const bytes = fs.readFileSync(new URL("../wasm/search17.wasm", import.meta.url));
const started = Date.now();

const { instance } = await WebAssembly.instantiate(bytes, {
  env: {
    host_now_ms: () => Date.now(),
    host_should_stop: () => (Date.now() - started > workerData.maxMs ? 1 : 0),
    host_progress: (best, checked18, checked19) => {
      parentPort.postMessage({ type: "progress", best, checked18, checked19 });
    },
  },
});

const seed = BigInt(workerData.seed);
const ok = instance.exports.run_search(Number(seed & 0xffffffffn), Number(seed >> 32n), workerData.tid);
if (!ok) {
  parentPort.postMessage({ type: "miss", best: instance.exports.best_clues() });
} else {
  const mem = new Uint8Array(instance.exports.memory.buffer);
  const p = instance.exports.puzzle_ptr();
  const s = instance.exports.solution_ptr();
  const puzzle = mem.slice(p, p + 81);
  const solution = mem.slice(s, s + 81);
  const check = verifySeventeen(puzzle);
  if (!check.ok) {
    parentPort.postMessage({ type: "error", message: "WASM result failed verification" });
  } else {
    parentPort.postMessage({
      type: "found",
      puzzleString: puzzleToString(puzzle),
      solutionString: puzzleToString(solution),
      elapsedMs: Date.now() - started,
    });
  }
}
