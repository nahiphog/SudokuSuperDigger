import { parentPort, workerData } from "node:worker_threads";
import fs from "node:fs";
import { clueCount, puzzleToString, verifyVariant } from "../js/variant.js";

const files = {
  classic: "search17.wasm",
  diagonal: "search_diag.wasm",
  queen: "search_queen.wasm",
  dutch: "search_dutch.wasm",
  pole: "search_pole.wasm",
  sums: "search_sums.wasm",
  touchy: "search_touchy.wasm",
  quadro: "search_quadro.wasm",
  anti: "search_anti.wasm",
  "one-of-each": "search_one_of_each.wasm",
  "double-diagonal": "search_double_diagonal.wasm",
  hashtag: "search_hashtag.wasm",
  "anti-king": "search_anti_king.wasm",
  "anti-knight": "search_anti_knight.wasm",
  "anti-king-and-anti-knight": "search_anti_king_knight.wasm",
  "anti-knight-or-anti-king": "search_anti_knight_or_king.wasm",
  entropy: "search_entropy.wasm",
  "anti-battenburg": "search_anti_battenburg.wasm",
  windoku: "search_windoku.wasm",
  "anti-windoku": "search_anti_windoku.wasm",
  "non-consecutive": "search_nonconsecutive.wasm",
  "disjoint-groups": "search_disjoint.wasm",
};
const file = files[workerData.variant] || "search_anti.wasm";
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
