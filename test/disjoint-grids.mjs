import { readFileSync } from "node:fs";
import {
  disjointGridsClueSplit,
  disjointGridsPuzzleToString,
  disjointGridsSolutionFits,
  disjointGridsStringToPuzzle,
  verifyDisjointGrids,
} from "../js/disjoint-grids.js";
import { analyzeStartingGrid } from "../js/seed.js";

function assert(cond, message) {
  if (!cond) throw new Error(message);
}

const samplePuzzle =
  ".3...18..5..............1....2.............7..6.72...4....84.....5..9.....1......5.........8.9....1........9.....5.8....7.......9..3.7....5..7.24........83..2.4..";
const sampleSolution =
  "237951846516438729894267135752143698143896572968725314679384251325619487481572963591834267684972351723651849267415983358769124149283675916548732472396518835127496";

assert(samplePuzzle.length === 162 && sampleSolution.length === 162, "sample strings are 162 characters");
const puzzle = disjointGridsStringToPuzzle(samplePuzzle);
assert(disjointGridsPuzzleToString(puzzle) === samplePuzzle, "disjoint grids round trip");
const zeros = disjointGridsStringToPuzzle(samplePuzzle.replace(/\./g, "0"));
assert(disjointGridsPuzzleToString(zeros) === samplePuzzle, "zero empties are accepted");
const check = verifyDisjointGrids(puzzle);
assert(check.ok && check.clues === 35 && check.solutions === 1, "sample disjoint grids puzzle is unique");
const solution = Uint8Array.from(sampleSolution, (ch) => ch.charCodeAt(0) - 48);
assert(disjointGridsSolutionFits(puzzle, solution), "sample solution fits both grids and the twin rule");
assert(Array.from(check.solution).join("") === sampleSolution, "solver recovers the sample solution");
const split = disjointGridsClueSplit(puzzle);
assert(split.a === 16 && split.b === 19 && split.total === 35, "sample clue split");

const twinClash = disjointGridsStringToPuzzle(sampleSolution.slice(0, 81) + sampleSolution.slice(0, 81));
assert(!verifyDisjointGrids(twinClash).ok, "identical twin grids are rejected");

const bytes = readFileSync(new URL("../wasm/search_disjoint_grids.wasm", import.meta.url));
const t0 = Date.now();
let best = null;
let instance;
({ instance } = await WebAssembly.instantiate(bytes, {
  env: {
    host_now_ms: () => Date.now(),
    host_should_stop: () => (Date.now() - t0 >= 6000 ? 1 : 0),
    host_progress: () => {},
    host_breakthrough: (clues) => {
      const mem = new Uint8Array(instance.exports.memory.buffer);
      const next = mem.slice(instance.exports.puzzle_ptr(), instance.exports.puzzle_ptr() + 162);
      const nextSolution = mem.slice(instance.exports.solution_ptr(), instance.exports.solution_ptr() + 162);
      if (!best || clues < best.clues) best = { clues, puzzle: next, solution: nextSolution };
    },
  },
}));
instance.exports.set_seed_mode(0);
instance.exports.run_search(7, 2, 1);
assert(best, "disjoint grids search published a puzzle");
const generated = verifyDisjointGrids(best.puzzle);
assert(generated.ok && generated.clues === best.clues, "generated disjoint grids puzzle is unique");
assert(disjointGridsSolutionFits(best.puzzle, generated.solution), "generated solution fits");

const rated = (() => {
  const src = readFileSync(new URL("../js/rating/disjoint-grids-rater.js", import.meta.url), "utf8");
  const fn = new Function(`${src}\nreturn rateDisjointGrids;`)();
  return fn(disjointGridsPuzzleToString(best.puzzle), disjointGridsPuzzleToString(generated.solution));
})();
assert(rated.rating && Number.isFinite(rated.score), "disjoint grids rating returns a tier and score");

const seed = analyzeStartingGrid("disjoint-grids", disjointGridsPuzzleToString(best.puzzle));
assert(seed.kind === "unique", "generated disjoint grids puzzle is a unique starting grid");
assert(seed.solution.length === 162, "disjoint grids seed solution length");

const complete = analyzeStartingGrid("disjoint-grids", sampleSolution);
assert(complete.kind === "complete", "completed disjoint grids pair is accepted");

console.log(
  "disjoint-grids ok",
  best.clues,
  rated.rating,
  rated.score,
  disjointGridsPuzzleToString(best.puzzle)
);
