import { readFileSync } from "node:fs";
import {
  canonicalVariant,
  pencilmarkClueCount,
  pencilmarkPuzzleToString,
  pencilmarkSolutionFits,
  pencilmarkStringToPuzzle,
  verifyPencilmark,
} from "../js/pencilmark.js";
import { analyzeStartingGrid } from "../js/seed.js";
import { ratingMode } from "../js/rating.js";

function assert(cond, message) {
  if (!cond) throw new Error(message);
}

assert(canonicalVariant("pencilmark") === "pencilmark-2", "pencilmark alias maps to Pencilmark 2");
assert(ratingMode("pencilmark") === "pencilmark-2", "rating alias maps to Pencilmark 2");
assert(ratingMode("pencilmark-3") === "pencilmark-3", "Pencilmark 3 has its own rating mode");

const sample2 = Array(81).fill(".");
sample2[0] = "17";
const parsed2 = pencilmarkStringToPuzzle(sample2.join(","), 2);
assert(parsed2[0] === ((1 << 0) | (1 << 6)), "Pencilmark 2 parses a 2-candidate mark");
assert(pencilmarkPuzzleToString(parsed2).split(",").length === 81, "Pencilmark string has 81 fields");

let rejected = false;
try {
  pencilmarkStringToPuzzle(sample2.join(","), 3);
} catch {
  rejected = true;
}
assert(rejected, "Pencilmark 3 rejects a 2-candidate mark");

const bytes = readFileSync(new URL("../wasm/search_pencilmark.wasm", import.meta.url));
const rateSrc = readFileSync(new URL("../js/rating/pencilmark-rater.js", import.meta.url), "utf8");
const ratePencilmark = new Function(`${rateSrc}\nreturn ratePencilmark;`)();

for (const [variant, size] of [["pencilmark-2", 2], ["pencilmark-3", 3], ["pencilmark", 2]]) {
  let instance;
  let best = null;
  const t0 = Date.now();
  ({ instance } = await WebAssembly.instantiate(bytes, {
    env: {
      host_now_ms: () => Date.now(),
      host_should_stop: () => (Date.now() - t0 >= 4000 ? 1 : 0),
      host_progress: () => {},
      host_breakthrough: (clues) => {
        const memory = instance.exports.memory.buffer;
        const puzzle = Array.from(new Uint16Array(memory, instance.exports.puzzle_ptr(), 81));
        const solution = Array.from(new Uint8Array(memory, instance.exports.solution_ptr(), 81));
        if (!best || clues < best.clues) best = { clues, puzzle, solution };
      },
    },
  }));
  instance.exports.set_mark_size(size);
  instance.exports.set_seed_mode(0);
  instance.exports.run_search(11 + size, 5, 1);
  assert(best, `${variant} search published a puzzle`);
  const text = pencilmarkPuzzleToString(best.puzzle);
  const puzzle = pencilmarkStringToPuzzle(text, size);
  const check = verifyPencilmark(puzzle, size);
  assert(check.ok && check.clues === best.clues, `${variant} puzzle is unique under the ${size}-candidate constraint`);
  assert(pencilmarkClueCount(puzzle) === best.clues, `${variant} marked-cell count`);
  assert(pencilmarkSolutionFits(puzzle, Uint8Array.from(best.solution), size), `${variant} published solution fits the marks`);
  assert(Array.from(check.solution).join("") === best.solution.join(""), `${variant} solver recovers the solution`);
  for (let i = 0; i < 81; i++) {
    if (!puzzle[i]) continue;
    let bits = 0;
    let mask = puzzle[i];
    while (mask) {
      bits++;
      mask &= mask - 1;
    }
    assert(bits === size, `${variant} marked cell ${i} holds exactly ${size} candidates`);
    assert(puzzle[i] & (1 << (best.solution[i] - 1)), `${variant} mark ${i} contains the solution digit`);
  }
  const wrongSize = size === 2 ? 3 : 2;
  const wrong = verifyPencilmark(puzzle, wrongSize);
  assert(!wrong.ok, `${variant} is not accepted under the other mark size`);
  const rated = ratePencilmark(text, best.solution.join(""));
  assert(rated.rating && Number.isFinite(rated.score), `${variant} rating returns a tier and score`);
  const seed = analyzeStartingGrid(variant, text);
  assert(seed.kind === "unique", `${variant} generated puzzle is a unique starting grid`);
  const complete = analyzeStartingGrid(variant, best.solution.join(""));
  assert(complete.kind === "complete", `${variant} accepts a completed solution seed`);
  console.log(variant, "ok", best.clues, rated.rating, rated.score);
  console.log(text);
  console.log(best.solution.join(""));
}
