import { readFileSync } from "node:fs";
import {
  EDGES_VARIANTS,
  bruteEdges,
  countEdges,
  edgeDifference,
  edgesCluesFor,
  edgesPuzzleToString,
  edgesStringToPuzzle,
  runEdgesSearch,
  sandwichSum,
  sumBeforeNine,
  verifyEdges,
  visibleBuildings,
  xSum,
} from "../js/edges.js";
import { analyzeStartingGrid } from "../js/seed.js";
import { ratingMode } from "../js/rating.js";

function assert(cond, message) {
  if (!cond) throw new Error(message);
}

const line = [1, 2, 3, 4, 5, 6, 7, 8, 9];
assert(sandwichSum(line) === 35, "sandwich sum of 1..9");
assert(sandwichSum([1, 9, 2, 3, 4, 5, 6, 7, 8]) === 0, "adjacent 1 and 9 sandwich to 0");
assert(edgeDifference(line) === 8, "edge difference of 1 and 9");
assert(visibleBuildings(line) === 9, "increasing line shows 9 buildings");
assert(visibleBuildings([9, 8, 7, 6, 5, 4, 3, 2, 1]) === 1, "decreasing line shows 1 building");
assert(xSum(line) === 1, "x-sum of a line starting with 1");
assert(sumBeforeNine(line) === 36, "sum before a final 9");
assert(sumBeforeNine([9, 1, 2, 3, 4, 5, 6, 7, 8]) === 0, "9 first sums to 0");

function mulberry32(seed) {
  let state = seed >>> 0;
  return () => {
    state |= 0;
    state = (state + 0x6d2b79f5) | 0;
    let t = Math.imul(state ^ (state >>> 15), 1 | state);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function fillGrid(rng) {
  const grid = new Uint8Array(81);
  const peers = (cell) => {
    const row = Math.floor(cell / 9);
    const col = cell % 9;
    const out = [];
    for (let i = 0; i < 9; i++) {
      out.push(row * 9 + i, i * 9 + col);
    }
    const br = Math.floor(row / 3) * 3;
    const bc = Math.floor(col / 3) * 3;
    for (let r = 0; r < 3; r++) for (let c = 0; c < 3; c++) out.push((br + r) * 9 + bc + c);
    return out;
  };
  const place = (cell) => {
    if (cell === 81) return true;
    const digits = [1, 2, 3, 4, 5, 6, 7, 8, 9];
    for (let i = digits.length - 1; i > 0; i--) {
      const j = Math.floor(rng() * (i + 1));
      const tmp = digits[i];
      digits[i] = digits[j];
      digits[j] = tmp;
    }
    for (const digit of digits) {
      if (peers(cell).some((peer) => grid[peer] === digit)) continue;
      grid[cell] = digit;
      if (place(cell + 1)) return true;
      grid[cell] = 0;
    }
    return false;
  };
  if (!place(0)) throw new Error("could not fill a grid");
  return grid;
}

const rateSrc = readFileSync(new URL("../js/rating/edges-rater.js", import.meta.url), "utf8");
const rateEdges = new Function(`${rateSrc}\nreturn rateEdges;`)();

for (const variant of EDGES_VARIANTS) {
  assert(ratingMode(variant) === variant, `${variant} rating mode`);
  const rng = mulberry32(variant.length * 97 + 11);
  let compared = 0;
  let uniqueCases = 0;
  let multiCases = 0;
  for (let n = 0; n < 24; n++) {
    const solution = fillGrid(rng);
    const clues = edgesCluesFor(solution, variant);
    const grid = Uint8Array.from(solution);
    const empties = n < 12 ? 3 + Math.floor(rng() * 4) : 8 + Math.floor(rng() * 5);
    for (let i = 0; i < empties; i++) grid[Math.floor(rng() * 81)] = 0;
    const slots = variant === "skyscraper" || variant === "x-sums" || variant === "sum-before-nine" ? 36 : 18;
    const drop = n < 12 ? 0.35 : 0.85;
    for (let i = 0; i < slots; i++) if (rng() < drop) clues[i] = -1;
    const exact = countEdges(grid, clues, variant, 3);
    const brute = bruteEdges(grid, clues, variant, 3);
    assert(!exact.incomplete, `${variant} exact count finished`);
    assert(exact.solutions === brute, `${variant} checker ${exact.solutions} != brute ${brute}`);
    compared++;
    if (brute === 1) uniqueCases++;
    if (brute > 1) multiCases++;
  }
  assert(compared === 24, `${variant} compared 24 cases`);
  assert(uniqueCases > 0, `${variant} saw a unique small case`);
  const looseGrid = Uint8Array.from(fillGrid(mulberry32(21)));
  for (let i = 0; i < 20; i++) looseGrid[i] = 0;
  const looseClues = new Int16Array(36).fill(-1);
  const looseExact = countEdges(looseGrid, looseClues, variant, 3);
  const looseBrute = bruteEdges(looseGrid, looseClues, variant, 3);
  assert(looseExact.solutions === looseBrute && looseBrute > 1, `${variant} loose grid matches brute force`);
  assert(multiCases > 0 || looseBrute > 1, `${variant} saw a non-unique small case`);

  const full = fillGrid(mulberry32(3));
  const fullClues = edgesCluesFor(full, variant);
  const fullCheck = verifyEdges({ grid: full, clues: fullClues }, variant);
  assert(fullCheck.ok, `${variant} full grid with all clues is unique`);
  const text = edgesPuzzleToString({ grid: full, clues: fullClues });
  const parsed = edgesStringToPuzzle(text, variant);
  assert(edgesPuzzleToString(parsed) === text, `${variant} string round trip`);
  const seeded = analyzeStartingGrid(variant, text);
  assert(seeded.kind === "unique", `${variant} full starting grid is unique`);
  const ratedFull = rateEdges(text, Array.from(full).join(""), variant);
  assert(ratedFull.rating && Number.isFinite(ratedFull.score), `${variant} full-grid rating`);

  let best = null;
  const started = Date.now();
  await runEdgesSearch({
    variant,
    seed: String(1000 + variant.length),
    shouldStop: () => Date.now() - started > 8000 || Boolean(best),
    onPuzzle: (msg) => {
      best = msg;
    },
  });
  assert(best, `${variant} search published a puzzle`);
  const puzzle = edgesStringToPuzzle(best.puzzle, variant);
  const check = verifyEdges(puzzle, variant);
  assert(check.ok, `${variant} published puzzle is unique`);
  assert(check.clues === best.clues, `${variant} objective matches`);
  assert(check.inside + check.outside === best.clues, `${variant} inside + outside`);
  const rated = rateEdges(best.puzzle, best.solution, variant);
  assert(rated.rating && rated.score > 0, `${variant} searched puzzle rating`);
  console.log(variant, "objective", best.clues, `${check.inside}+${check.outside}`, rated.rating, rated.score);
}

console.log("edges ok");
