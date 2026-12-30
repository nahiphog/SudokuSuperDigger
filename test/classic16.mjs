import { readFileSync } from "node:fs";
import {
  classic16ClueCount,
  classic16PuzzleToString,
  classic16SolutionFits,
  classic16StringToPuzzle,
  solveClassic16,
  verifyClassic16,
} from "../js/classic16.js";
import { analyzeStartingGrid } from "../js/seed.js";

function assert(cond, message) {
  if (!cond) throw new Error(message);
}

function decodeCompact(text) {
  assert(text.length === 256, "compact grid must be 256 characters");
  const puzzle = new Uint8Array(256);
  for (let i = 0; i < 256; i++) {
    const ch = text[i];
    if (ch === ".") puzzle[i] = 0;
    else if (ch >= "1" && ch <= "9") puzzle[i] = ch.charCodeAt(0) - 48;
    else if (ch >= "A" && ch <= "G") puzzle[i] = ch.charCodeAt(0) - 55;
    else throw new Error("invalid compact character");
  }
  return puzzle;
}

const compact = ".".repeat(256);
const parsed = classic16StringToPuzzle(compact);
assert(parsed.length === 256 && parsed.every((value) => value === 0), "compact blanks");

const tokens = Array.from({ length: 256 }, (_, i) => (i === 0 ? "16" : i === 1 ? "10" : ".")).join(" ");
const tokenGrid = classic16StringToPuzzle(tokens);
assert(tokenGrid[0] === 16 && tokenGrid[1] === 10, "token parse");
const roundTrip = classic16StringToPuzzle(classic16PuzzleToString(tokenGrid));
assert(roundTrip[0] === 16 && roundTrip[1] === 10, "token round trip");

const emptyCheck = verifyClassic16(new Uint8Array(256));
assert(emptyCheck.solutions === 2 && !emptyCheck.unique, "empty grid is not unique");

// 78-clue Classic 16×16 from the v2 engine. Compact A-G form, including adjacent digits.
const fixturePuzzle = decodeCompact(
  "5......G1...7...A...6..F..8.....G..1.A.3......9C7....CE.6.F..B2.......2.C.......2...1...8...F5B.8..3..B6.A.7.....7...E.5...6..3......28CB........936.1....E..7.A...C.....G.......F.......5..G8.3..2.......5.8F7....F.3.....9...D..C.B6....3...5....B8....27A.1..",
);
const fixtureSolution = decodeCompact(
  "526E9B4G1CAD738FACB96D1F3782E4G5G8F12A73EB45D69C734D5CE869FGAB21FBE5382DC4G169A7269G17CA8ED3F5B484D3F9B65A271CEGC71A4EG59FB62D38DG57A28CB31F9E464936G15B2DE8C7FAE18C7F39AG6452DBBFA2D46E759CG8133A24CG91D65B8F7E157FE3A248C9BG6D9DC8B6F7G13E4A526EGB85D4F27A31C9",
);
assert(classic16ClueCount(fixturePuzzle) === 78, "fixture has 78 clues");
assert(classic16SolutionFits(fixturePuzzle, fixtureSolution), "fixture solution fits");
const fixtureStart = Date.now();
const fixtureCheck = verifyClassic16(fixturePuzzle);
const fixtureMs = Date.now() - fixtureStart;
assert(fixtureCheck.ok && fixtureCheck.unique && fixtureCheck.clues === 78, "78-clue fixture is unique");
assert(fixtureCheck.solution.every((value, index) => value === fixtureSolution[index]), "78-clue solution matches");
assert(fixtureMs < 1000, `78-clue verify took ${fixtureMs}ms`);
const solved = solveClassic16(fixturePuzzle);
assert(solved && solved.every((value, index) => value === fixtureSolution[index]), "solveClassic16 recovers the fixture");

const rescuedPuzzle = decodeCompact(
  "....D.B....C.......F...1......GE4...C.3.2..B............D......9B25.............C3..........G...D.........9....F.......7..8E..962B..........4C.....G.9AE..1.....5.3.........DB.......6....F........8.7.......3...1GE.....96.........B...A...C2D....9......E.....",
);
const rescuedSolution = decodeCompact(
  "E712D8B69G4CAF539ACF54218637BDGE4GD5CF392EAB1678386BEG7ADF5124C9B2569AF317DG8E4CC39785E46ABFG12DDE81GC6243957ABFGFA41BD7C28E35962BEAF35DG8794C6186FG49AEBC1D5732593C71G8E426DBFA147D26CB35FAE98GAD28671GFBC493E571GE3D4C5962F8AB6543BE9FA1G8C2D7FCB9A2857DE36G14",
);
assert(classic16ClueCount(rescuedPuzzle) === 58, "rescued fixture has 58 clues");
const rescuedCheck = verifyClassic16(rescuedPuzzle);
assert(rescuedCheck.ok && rescuedCheck.unique, "58-clue rescued puzzle is unique");
assert(rescuedCheck.solution.every((value, index) => value === rescuedSolution[index]), "58-clue solution matches");

const bytes = readFileSync(new URL("../wasm/search_classic16.wasm", import.meta.url));
const t0 = Date.now();
let best = null;
let instance;
({ instance } = await WebAssembly.instantiate(bytes, {
  env: {
    host_now_ms: () => Date.now(),
    host_should_stop: () => (Date.now() - t0 >= 20000 || (best && best.clues <= 76) ? 1 : 0),
    host_progress: () => {},
    host_breakthrough: (clues) => {
      const mem = new Uint8Array(instance.exports.memory.buffer);
      const puzzle = mem.slice(instance.exports.puzzle_ptr(), instance.exports.puzzle_ptr() + 256);
      const solution = mem.slice(instance.exports.solution_ptr(), instance.exports.solution_ptr() + 256);
      if (!best || clues < best.clues) best = { clues, puzzle, solution };
    },
  },
}));
for (const name of [
  "run_search",
  "puzzle_ptr",
  "solution_ptr",
  "best_clues",
  "seed_solution_ptr",
  "seed_puzzle_ptr",
  "set_seed_mode",
  "reset_search_state",
  "memcpy",
  "memset",
]) {
  assert(typeof instance.exports[name] === "function", `missing export ${name}`);
}
instance.exports.set_seed_mode(0);
instance.exports.run_search(11, 2, 1);
assert(best, "search published a puzzle");
assert(best.clues <= 76, `WASM search stayed at ${best.clues} clues`);
const verifyStart = Date.now();
const check = verifyClassic16(best.puzzle);
const verifyMs = Date.now() - verifyStart;
assert(check.ok && check.clues === best.clues, "published puzzle is unique");
assert(verifyMs < 5000, `verifyClassic16 took ${verifyMs}ms`);
assert(best.solution.every((value) => value >= 1 && value <= 16), "solution uses 1..16");

const rated = (() => {
  const src = readFileSync(new URL("../js/rating/classic16-rater.js", import.meta.url), "utf8");
  const fn = new Function(`${src}\nreturn rateClassic16;`)();
  return fn(classic16PuzzleToString(best.puzzle), classic16PuzzleToString(check.solution));
})();
assert(rated.rating && Number.isFinite(rated.score), "rating returns a tier and score");

const seed = analyzeStartingGrid("classic-16", classic16PuzzleToString(best.puzzle));
assert(seed.kind === "unique", "generated puzzle is a unique starting grid");

assert(instance.exports.best_clues() === best.clues, "best clue count stays available after the first search");
instance.exports.reset_search_state();
assert(instance.exports.best_clues() === 257, "reset clears the stored best");

const seedBytes = readFileSync(new URL("../wasm/search_classic16.wasm", import.meta.url));
let seedStopAt = 0;
let seededBest = null;
let seedInstance;
({ instance: seedInstance } = await WebAssembly.instantiate(seedBytes, {
  env: {
    host_now_ms: () => Date.now(),
    host_should_stop: () => (Date.now() >= seedStopAt ? 1 : 0),
    host_progress: () => {},
    host_breakthrough: (clues) => {
      const mem = new Uint8Array(seedInstance.exports.memory.buffer);
      const puzzle = mem.slice(seedInstance.exports.puzzle_ptr(), seedInstance.exports.puzzle_ptr() + 256);
      if (!seededBest || clues < seededBest.clues) seededBest = { clues, puzzle };
    },
  },
}));
const seedMem = new Uint8Array(seedInstance.exports.memory.buffer);
seedMem.set(fixtureSolution, seedInstance.exports.seed_solution_ptr());
seedMem.set(fixturePuzzle, seedInstance.exports.seed_puzzle_ptr());
seedInstance.exports.set_seed_mode(2);
seedStopAt = Date.now() + 8000;
seedInstance.exports.run_search(21, 8, 1);
assert(seededBest, "seeded search published a puzzle");
assert(seededBest.clues < 78, `seeded search stayed at ${seededBest.clues} clues`);
const seededCheck = verifyClassic16(seededBest.puzzle);
assert(seededCheck.ok && seededCheck.unique, "seeded puzzle is unique");
const afterSeed = seedInstance.exports.best_clues();
seedStopAt = Date.now() + 1500;
seedInstance.exports.run_search(22, 9, 1);
assert(seedInstance.exports.best_clues() <= afterSeed, "a later search keeps the seeded best");

console.log("classic16 ok", best.clues, rated.rating, rated.score, `fixture ${fixtureMs}ms`, `seeded ${seededBest.clues}`);
