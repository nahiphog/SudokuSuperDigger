import { readFileSync } from "node:fs";
import {
  eitherOrPuzzleToString,
  eitherOrSolutionFits,
  eitherOrSolutionToString,
  eitherOrStringToPuzzle,
  verifyEitherOr,
} from "../js/either-or.js";
import { analyzeStartingGrid } from "../js/seed.js";

function assert(cond, message) {
  if (!cond) throw new Error(message);
}

const sample =
  "000000490030020000000000000004000000465000190000000060074000000000000809000000000300006000000000700000000010000000000000000000000000002000000100";
const puzzle = eitherOrStringToPuzzle(sample);
assert(eitherOrPuzzleToString(puzzle) === sample, "either or round trip");
const check = verifyEitherOr(puzzle);
assert(check.ok && check.clues === 21, "sample either or puzzle is unique");
assert(eitherOrSolutionFits(puzzle, check.solution), "sample solution fits");

const bytes = readFileSync(new URL("../wasm/search_either_or.wasm", import.meta.url));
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
      const solution = mem.slice(instance.exports.solution_ptr(), instance.exports.solution_ptr() + 81);
      if (!best || clues < best.clues) best = { clues, puzzle: next, solution };
    },
  },
}));
instance.exports.set_seed_mode(0);
instance.exports.run_search(5, 1, 1);
assert(best, "either or search published a puzzle");
const generated = verifyEitherOr(best.puzzle);
assert(generated.ok && generated.clues === best.clues, "generated either or puzzle is unique");
assert(eitherOrSolutionFits(best.puzzle, generated.solution), "generated solution fits");

const rated = (() => {
  const src = readFileSync(new URL("../js/rating/either-or-rater.js", import.meta.url), "utf8");
  const fn = new Function(`${src}\nreturn rateEitherOr;`)();
  return fn(eitherOrPuzzleToString(best.puzzle), eitherOrSolutionToString(generated.solution));
})();
assert(rated.rating && Number.isFinite(rated.score), "either or rating returns a tier and score");

const seed = analyzeStartingGrid("either-or", eitherOrPuzzleToString(best.puzzle));
assert(seed.kind === "unique", "generated either or puzzle is a unique starting grid");

console.log("either-or ok", best.clues, rated.rating, rated.score, eitherOrPuzzleToString(best.puzzle));
