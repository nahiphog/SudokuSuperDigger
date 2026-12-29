import { parentPort, workerData } from "node:worker_threads";
import fs from "node:fs";
import { verifyUnique, puzzleToString } from "./solver.js";

const bytes = fs.readFileSync(new URL("../wasm/search17.wasm", import.meta.url));
const started = Date.now();
let instance;
let reported = false;

({ instance } = await WebAssembly.instantiate(bytes, {
  env: {
    host_now_ms: () => Date.now(),
    host_should_stop: () => (Date.now() - started > workerData.maxMs ? 1 : 0),
    host_progress: () => {},
    host_breakthrough: (clues) => {
      if (reported || clues > 17) return;
      const mem = new Uint8Array(instance.exports.memory.buffer);
      const puzzle = mem.slice(instance.exports.puzzle_ptr(), instance.exports.puzzle_ptr() + 81);
      const check = verifyUnique(puzzle);
      if (!check.complete || !check.unique || !check.solution || check.clues !== clues) return;
      reported = true;
      parentPort.postMessage({
        type: "found",
        puzzleString: puzzleToString(puzzle),
        solutionString: puzzleToString(check.solution),
        elapsedMs: Date.now() - started,
      });
    },
  },
}));

const seed = BigInt(workerData.seed);
instance.exports.run_search(Number(seed & 0xffffffffn), Number(seed >> 32n), workerData.tid);
if (!reported) parentPort.postMessage({ type: "miss", best: instance.exports.best_clues() });
