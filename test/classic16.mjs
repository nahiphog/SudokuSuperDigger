import { readFileSync } from "node:fs";
import {
  classic16PuzzleToString,
  classic16StringToPuzzle,
  verifyClassic16,
} from "../js/classic16.js";
import { analyzeStartingGrid } from "../js/seed.js";

function assert(cond, message) {
  if (!cond) throw new Error(message);
}

const compact = ".".repeat(256);
const parsed = classic16StringToPuzzle(compact);
assert(parsed.length === 256 && parsed.every((value) => value === 0), "compact blanks");

const tokens = Array.from({ length: 256 }, (_, i) => (i === 0 ? "16" : i === 1 ? "10" : ".")).join(" ");
const tokenGrid = classic16StringToPuzzle(tokens);
assert(tokenGrid[0] === 16 && tokenGrid[1] === 10, "token parse");
const roundTrip = classic16StringToPuzzle(classic16PuzzleToString(tokenGrid));
assert(roundTrip[0] === 16 && roundTrip[1] === 10, "token round trip");

const bytes = readFileSync(new URL("../wasm/search_classic16.wasm", import.meta.url));
const t0 = Date.now();
let best = null;
let instance;
({ instance } = await WebAssembly.instantiate(bytes, {
  env: {
    host_now_ms: () => Date.now(),
    host_should_stop: () => (Date.now() - t0 >= 4000 || (best && best.clues <= 120) ? 1 : 0),
    host_progress: () => {},
    host_breakthrough: (clues) => {
      const mem = new Uint8Array(instance.exports.memory.buffer);
      const puzzle = mem.slice(instance.exports.puzzle_ptr(), instance.exports.puzzle_ptr() + 256);
      const solution = mem.slice(instance.exports.solution_ptr(), instance.exports.solution_ptr() + 256);
      if (!best || clues < best.clues) best = { clues, puzzle, solution };
    },
  },
}));
instance.exports.set_seed_mode(0);
instance.exports.run_search(11, 2, 1);
assert(best, "search published a puzzle");
const check = verifyClassic16(best.puzzle);
assert(check.ok && check.clues === best.clues, "published puzzle is unique");
assert(best.solution.every((value) => value >= 1 && value <= 16), "solution uses 1..16");

const rated = (() => {
  const src = readFileSync(new URL("../js/rating/classic16-rater.js", import.meta.url), "utf8");
  const fn = new Function(`${src}\nreturn rateClassic16;`)();
  return fn(classic16PuzzleToString(best.puzzle), classic16PuzzleToString(check.solution));
})();
assert(rated.rating && Number.isFinite(rated.score), "rating returns a tier and score");

const seed = analyzeStartingGrid("classic-16", classic16PuzzleToString(best.puzzle));
assert(seed.kind === "unique", "generated puzzle is a unique starting grid");

console.log("classic16 ok", best.clues, rated.rating, rated.score);
