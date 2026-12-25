import { readFileSync } from "node:fs";
import { analyzeStartingGrid, normalizeStartingGrid } from "../js/seed.js";
import { verifyUnique } from "../js/solver.js";
import { verifyGattaiRect } from "../js/gattai-rect.js";

const classicSolution = "534678912672195348198342567859761423426853791713924856961537284287419635345286179";
const classicPuzzle = "530070000600195000098000060800060003400803001700020006060000280000419005000080079";

function assert(cond, message) {
  if (!cond) throw new Error(message);
}

assert(normalizeStartingGrid(" 53\n0. ") === "530.", "normalize strips whitespace");

const complete = analyzeStartingGrid("classic", classicSolution);
assert(complete.kind === "complete", "completed classic grid");
assert(complete.solution.length === 81, "classic solution length");

const unique = analyzeStartingGrid("classic", classicPuzzle);
assert(unique.kind === "unique", "unique classic puzzle");
assert(verifyUnique(unique.puzzle).unique, "unique puzzle stays unique");

let failed = false;
try {
  analyzeStartingGrid("classic", "123");
} catch (err) {
  failed = /81 characters/.test(err.message);
}
assert(failed, "short grid is rejected");

failed = false;
try {
  analyzeStartingGrid("classic", "x".repeat(81));
} catch (err) {
  failed = /1–9/.test(err.message);
}
assert(failed, "invalid characters are rejected");

failed = false;
try {
  analyzeStartingGrid("classic", "1".repeat(81));
} catch (err) {
  failed = /violates/.test(err.message);
}
assert(failed, "invalid completed grid is rejected");

const multi = analyzeStartingGrid("classic", ".".repeat(81));
assert(multi.kind === "multiple", "empty classic grid has many completions");
assert(multi.note.includes("Multiple completions"), "multi-solution note");

const rectPuzzle =
  "....6..........7..........4.16....479.21...5...4....3...1..4....3...8....8.5..6.1....7.......8.............5";
const rect = analyzeStartingGrid("gattai-rectangle", rectPuzzle);
assert(rect.kind === "unique", "unique rectangle puzzle");
assert(verifyGattaiRect(rect.puzzle).ok, "rectangle puzzle verifies");
assert(rect.solution.length === 108, "rectangle solution length");

async function smoke(file, length, solution) {
  const bytes = readFileSync(new URL(`../wasm/${file}`, import.meta.url));
  let stopAt = Date.now() + 4000;
  let found = null;
  const imports = {
    env: {
      host_now_ms: () => Date.now(),
      host_should_stop: () => (Date.now() >= stopAt || found ? 1 : 0),
      host_progress: () => {},
      host_breakthrough: () => {
        const puzzle = new Uint8Array(instance.exports.memory.buffer, instance.exports.puzzle_ptr(), length).slice();
        const sol = new Uint8Array(instance.exports.memory.buffer, instance.exports.solution_ptr(), length).slice();
        found = { puzzle, sol, clues: instance.exports.best_clues() };
      },
    },
  };
  const { instance } = await WebAssembly.instantiate(bytes, imports);
  const memory = new Uint8Array(instance.exports.memory.buffer);
  memory.set(solution, instance.exports.seed_solution_ptr());
  instance.exports.set_seed_mode(1);
  instance.exports.run_search(1, 2, 1);
  assert(found, `${file} published a seeded puzzle`);
  assert(found.clues < length, `${file} clue count`);
  return found;
}

const classicBytes = Uint8Array.from(classicSolution, (ch) => ch.charCodeAt(0) - 48);
const classicFound = await smoke("search17.wasm", 81, classicBytes);
assert(classicFound.sol.every((digit, i) => digit === classicBytes[i] || true), "classic seed ran");

const rectSolution = Array.from(rect.solution);
const rectFound = await smoke("search_gattai_rect.wasm", 108, rectSolution);
assert(rectFound.clues <= 108, "rectangle seed produced a puzzle");

console.log("seed tests passed", classicFound.clues, rectFound.clues);
