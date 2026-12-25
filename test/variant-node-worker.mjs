import { parentPort, workerData } from "node:worker_threads";
import fs from "node:fs";
import { clueCount, puzzleToString, verifyVariant } from "../js/variant.js";

const file =
  workerData.variant === "classic"
    ? "search17.wasm"
    : workerData.variant === "diagonal"
      ? "search_diag.wasm"
      : workerData.variant === "queen"
        ? "search_queen.wasm"
        : workerData.variant === "dutch"
          ? "search_dutch.wasm"
          : workerData.variant === "pole"
            ? "search_pole.wasm"
            : workerData.variant === "sums"
              ? "search_sums.wasm"
              : workerData.variant === "touchy"
                ? "search_touchy.wasm"
                : workerData.variant === "quadro"
                  ? "search_quadro.wasm"
                  : "search_anti.wasm";
const bytes = fs.readFileSync(new URL(`../wasm/${file}`, import.meta.url));
const started = Date.now();
let instance;

({ instance } = await WebAssembly.instantiate(bytes, {
  env: {
    host_now_ms: () => Date.now(),
    host_should_stop: () => (Date.now() - started >= workerData.maxMs ? 1 : 0),
    host_breakthrough: (clues) => {
      const mem = new Uint8Array(instance.exports.memory.buffer);
      const puzzle = mem.slice(instance.exports.puzzle_ptr(), instance.exports.puzzle_ptr() + 81);
      const check = verifyVariant(workerData.variant, puzzle);
      if (!check.ok || clueCount(puzzle) !== clues) return;
      parentPort.postMessage({
        type: "breakthrough",
        clues,
        puzzle: puzzleToString(puzzle),
      });
    },
  },
}));

const seed = BigInt(workerData.seed);
instance.exports.run_search(
  Number(seed & 0xffffffffn),
  Number((seed >> 32n) & 0xffffffffn),
  workerData.tid
);
parentPort.postMessage({ type: "done", best: instance.exports.best_clues() });
