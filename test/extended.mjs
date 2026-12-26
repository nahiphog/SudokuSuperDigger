import { readFileSync } from "node:fs";
import {
  extendedPuzzleToString,
  extendedSolutionFits,
  extendedStringToPuzzle,
  isExtendedBlack,
  verifyExtended,
} from "../js/extended.js";
import { analyzeStartingGrid } from "../js/seed.js";

function assert(cond, message) {
  if (!cond) throw new Error(message);
}

assert(isExtendedBlack(9) && isExtendedBlack(3 * 12 + 3) && isExtendedBlack(6 * 12 + 6) && isExtendedBlack(9 * 12), "version 2 black boxes");
assert(!isExtendedBlack(0) && !isExtendedBlack(3 * 12 + 6), "active cells stay open");

const sample =
  "............3...1.9.....6....2.47..........3.8...7......6.....1.......5....8.6.....2..9...........5.......97.......2.6.....9............3.5.....";
const puzzle = extendedStringToPuzzle(sample);
assert(extendedPuzzleToString(puzzle) === sample, "extended round trip");
const check = verifyExtended(puzzle);
assert(check.ok && check.clues === 25, "sample extended puzzle is unique");
assert(extendedSolutionFits(puzzle, check.solution), "sample solution fits");

const bytes = readFileSync(new URL("../wasm/search_extended.wasm", import.meta.url));
const t0 = Date.now();
let best = null;
let instance;
({ instance } = await WebAssembly.instantiate(bytes, {
  env: {
    host_now_ms: () => Date.now(),
    host_should_stop: () => (Date.now() - t0 >= 4000 ? 1 : 0),
    host_progress: () => {},
    host_breakthrough: (clues) => {
      const mem = new Uint8Array(instance.exports.memory.buffer);
      const next = mem.slice(instance.exports.puzzle_ptr(), instance.exports.puzzle_ptr() + 144);
      const solution = mem.slice(instance.exports.solution_ptr(), instance.exports.solution_ptr() + 144);
      if (!best || clues < best.clues) best = { clues, puzzle: next, solution };
    },
  },
}));
instance.exports.set_seed_mode(0);
instance.exports.run_search(7, 2, 1);
assert(best, "extended search published a puzzle");
const generated = verifyExtended(best.puzzle);
assert(generated.ok && generated.clues === best.clues, "generated extended puzzle is unique");
assert(extendedSolutionFits(best.puzzle, generated.solution), "generated solution fits");

const rated = (() => {
  const src = readFileSync(new URL("../js/rating/extended-rater.js", import.meta.url), "utf8");
  const fn = new Function(`${src}\nreturn rateExtended;`)();
  return fn(extendedPuzzleToString(best.puzzle), extendedPuzzleToString(generated.solution));
})();
assert(rated.rating && Number.isFinite(rated.score), "extended rating returns a tier and score");

const seed = analyzeStartingGrid("extended", extendedPuzzleToString(best.puzzle));
assert(seed.kind === "unique", "generated extended puzzle is a unique starting grid");

console.log("extended ok", best.clues, rated.rating, rated.score, extendedPuzzleToString(best.puzzle));
