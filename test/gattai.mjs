import { readFileSync } from "node:fs";
import vm from "node:vm";
import {
  GATTAI_ACTIVE,
  GATTAI_UNITS,
  gattaiClueCount,
  gattaiPuzzleToString,
  gattaiStringToPuzzle,
  verifyGattai,
} from "../js/gattai.js";
import {
  GATTAI_RECT_UNITS,
  gattaiRectClueCount,
  gattaiRectPuzzleToString,
  gattaiRectStringToPuzzle,
  verifyGattaiRect,
} from "../js/gattai-rect.js";

if (GATTAI_UNITS.length !== 50) throw new Error("expected 50 houses");
if (GATTAI_ACTIVE.length !== 126) throw new Error("expected 126 active cells");

const puzzleText =
  "..9....2......8...79.....6..............6.1..5....3..2............4....6....3..8.2..1..5.....1..7.........3.........5.9....4..............63....";
const solutionText =
  "519387624...348216795...267495831...852964173582473152968374691873452916924731586249186529347168735648219735...316825497...485791623...297634851";

const puzzle = gattaiStringToPuzzle(puzzleText);
const check = verifyGattai(puzzle);
if (!check.ok || check.solutions !== 1) throw new Error("sample puzzle is not unique");
if (gattaiPuzzleToString(check.solution) !== solutionText) throw new Error("sample solution mismatch");
if (gattaiClueCount(puzzle) !== 26) throw new Error("sample clue count");

// Independent backtracking count, without the page solver's candidate masks.
function independentCount(givens) {
  const values = Uint8Array.from(givens);
  const peers = Array.from({ length: 144 }, () => new Set());
  for (const unit of GATTAI_UNITS) {
    for (const a of unit) for (const b of unit) if (a !== b) peers[a].add(b);
  }
  let found = 0;
  function search() {
    if (found >= 2) return;
    let best = -1;
    let options = null;
    for (const index of GATTAI_ACTIVE) {
      if (values[index]) continue;
      const used = new Set();
      for (const peer of peers[index]) if (values[peer]) used.add(values[peer]);
      const possible = [];
      for (let d = 1; d <= 9; d++) if (!used.has(d)) possible.push(d);
      if (!possible.length) return;
      if (!options || possible.length < options.length) {
        best = index;
        options = possible;
      }
    }
    if (best < 0) {
      found++;
      return;
    }
    for (const digit of options) {
      values[best] = digit;
      search();
      values[best] = 0;
      if (found >= 2) return;
    }
  }
  search();
  return found;
}

if (independentCount(puzzle) !== 1) throw new Error("independent check failed");

const context = { console };
vm.createContext(context);
for (const file of ["gattai-remote-pairs.js", "gattai-phistomefel-ring.js", "gattai-rater.js"]) {
  vm.runInContext(readFileSync(new URL(`../js/rating/${file}`, import.meta.url), "utf8"), context);
}
const rated = context.rateGattai(puzzleText, solutionText);
if (!rated.rating || !Number.isFinite(rated.score)) throw new Error("rating failed");
console.log("gattai slide ok", rated.rating, rated.score);

const rectPuzzle =
  "9......7......4...1.......95....34...2..............91..6..8..7.3.9.2..........65...5.....2............1....";
const rectSolution =
  "943816572267594138158237649579123486621489753384675291416358927735962814892741365148597632257836149963214578";
const rect = gattaiRectStringToPuzzle(rectPuzzle);
const rectCheck = verifyGattaiRect(rect);
if (!rectCheck.ok || rectCheck.solutions !== 1) throw new Error("rectangle puzzle is not unique");
if (gattaiRectPuzzleToString(rectCheck.solution) !== rectSolution) throw new Error("rectangle solution mismatch");
if (GATTAI_RECT_UNITS.length !== 42) throw new Error("expected 42 rectangle houses");
const rectRated = context.rateGattai(rectPuzzle, rectSolution, "rectangle");
if (!rectRated.rating || !Number.isFinite(rectRated.score)) throw new Error("rectangle rating failed");
console.log("gattai rectangle ok", rectRated.rating, rectRated.score, gattaiRectClueCount(rect));
