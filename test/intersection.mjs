import { readFileSync } from "node:fs";
import {
  intersectionClueCount,
  intersectionPuzzleToString,
  intersectionSolutionFits,
  intersectionStringToPuzzle,
  verifyIntersection,
} from "../js/intersection.js";
import { analyzeStartingGrid } from "../js/seed.js";

function assert(cond, message) {
  if (!cond) throw new Error(message);
}

const modes = [
  ["intersection_sum", "sum", 0],
  ["intersection_product", "product", 1],
  ["intersection_pencilmark", "pencilmark", 2],
];

const roundTrip = intersectionStringToPuzzle("21,0,0,0,0,0,0,0,0," + Array(72).fill("0").join(","), "pencilmark");
assert(roundTrip[0] === 12, "pencilmark parse sorts clue digits");
assert(intersectionPuzzleToString(roundTrip).split(",").length === 81, "intersection string has 81 fields");

const bytes = readFileSync(new URL("../wasm/search_intersection.wasm", import.meta.url));
const rateSrc = readFileSync(new URL("../js/rating/intersection-rater.js", import.meta.url), "utf8");
const rateIntersection = new Function(`${rateSrc}\nreturn rateIntersection;`)();

for (const [variant, mode, index] of modes) {
  let instance;
  let best = null;
  const t0 = Date.now();
  ({ instance } = await WebAssembly.instantiate(bytes, {
    env: {
      host_now_ms: () => Date.now(),
      host_should_stop: () => (Date.now() - t0 >= 5000 ? 1 : 0),
      host_progress: () => {},
      host_breakthrough: (clues) => {
        const memory = instance.exports.memory.buffer;
        const puzzle = Array.from(new Uint16Array(memory, instance.exports.puzzle_ptr(), 81));
        const solution = Array.from(new Uint8Array(memory, instance.exports.solution_ptr(), 81));
        if (!best || clues < best.clues) best = { clues, puzzle, solution };
      },
    },
  }));
  instance.exports.set_clue_mode(index);
  instance.exports.set_seed_mode(0);
  instance.exports.run_search(9 + index, 4, 1);
  assert(best, `${mode} search published a puzzle`);
  const text = intersectionPuzzleToString(best.puzzle);
  const puzzle = intersectionStringToPuzzle(text, mode);
  const check = verifyIntersection(puzzle, mode);
  assert(check.ok && check.clues === best.clues, `${mode} puzzle is unique`);
  assert(intersectionClueCount(puzzle) === best.clues, `${mode} clue count`);
  assert(intersectionSolutionFits(puzzle, Uint8Array.from(best.solution), mode), `${mode} published solution fits`);
  assert(Array.from(check.solution).join("") === best.solution.join(""), `${mode} solver recovers the solution`);
  const rated = rateIntersection(text, best.solution.join(""), mode);
  assert(rated.rating && Number.isFinite(rated.score), `${mode} rating returns a tier and score`);
  const seed = analyzeStartingGrid(variant, text);
  assert(seed.kind === "unique", `${mode} generated puzzle is a unique starting grid`);
  console.log(mode, "ok", best.clues, rated.rating, rated.score, text);
}
