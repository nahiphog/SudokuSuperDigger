import {
  EnumCtx,
  State,
  clueCount,
  isValidGrid,
  solveCount,
  solveEnum,
  stringToPuzzle,
  verifyUnique,
} from "../js/solver.js";
import { digToMinimal, genFullGrid } from "../js/search.js";
import { Rng } from "../js/rng.js";

function bruteCount(p, limit) {
  const g = Uint8Array.from(p);
  let count = 0;
  function ok(i, d) {
    const r = (i / 9) | 0;
    const c = i % 9;
    for (let k = 0; k < 9; k++) {
      if (g[r * 9 + k] === d || g[k * 9 + c] === d) return false;
    }
    const br = ((r / 3) | 0) * 3;
    const bc = ((c / 3) | 0) * 3;
    for (let rr = 0; rr < 3; rr++) {
      for (let cc = 0; cc < 3; cc++) {
        if (g[(br + rr) * 9 + bc + cc] === d) return false;
      }
    }
    return true;
  }
  function rec() {
    if (count >= limit) return;
    let best = -1;
    let bestN = 10;
    let bestMask = 0;
    for (let i = 0; i < 81; i++) {
      if (g[i]) continue;
      let mask = 0;
      let n = 0;
      for (let d = 1; d <= 9; d++) {
        if (ok(i, d)) {
          mask |= 1 << d;
          n++;
        }
      }
      if (n === 0) return;
      if (n < bestN) {
        bestN = n;
        best = i;
        bestMask = mask;
        if (n === 1) break;
      }
    }
    if (best < 0) {
      count++;
      return;
    }
    for (let d = 1; d <= 9; d++) {
      if (bestMask & (1 << d)) {
        g[best] = d;
        rec();
        g[best] = 0;
        if (count >= limit) return;
      }
    }
  }
  rec();
  return count;
}

const wiki = stringToPuzzle(
  "53..7....6..195....98....6.8...6...34..8.3..17...2...6.6....28....419..5....8..79"
);
if (bruteCount(wiki, 3) !== 1) throw new Error("oracle wiki");

const rng = new Rng(99n, 1);
const state = new State();
const ctx = new EnumCtx();

for (let n = 0; n < 30; n++) {
  const g = new Uint8Array(81);
  genFullGrid(g, rng, state);
  if (!isValidGrid(g)) throw new Error("invalid full grid");
  const clues = digToMinimal(g, rng, state);
  if (clues !== clueCount(g)) throw new Error("clue mismatch");
  const fast = solveCount(g, 3, state);
  const slow = bruteCount(g, 3);
  if (fast !== slow) throw new Error(`count mismatch ${fast} ${slow} ${n}`);
  if (fast !== 1) throw new Error("minimal dig not unique");
  // Every remaining clue is necessary.
  for (let i = 0; i < 81; i++) {
    if (!g[i]) continue;
    const saved = g[i];
    g[i] = 0;
    if (solveCount(g, 2, state) === 1) throw new Error("dig was not minimal");
    if (bruteCount(g, 2) < 2) throw new Error("oracle says removal still unique");
    g[i] = saved;
  }
  // Enumeration of the puzzle itself must find exactly one solution and finish.
  const ns = solveEnum(g, 8, 100000, ctx, null, 1, state);
  if (ctx.aborted || ns !== 1) throw new Error("enum of unique puzzle failed");
  const v = verifyUnique(g, state);
  if (!v.unique) throw new Error("verifyUnique failed");
}

// Budget cutoff must set aborted and must not be treated as complete.
const loose = stringToPuzzle(
  "53..7....6..195....98....6.8...6...34..8.3..17...2...6.6....28....419..5....8..79"
);
// Remove many clues so there are multiple solutions, then cap nodes at 1.
for (let i = 0; i < 81; i++) if (i % 3) loose[i] = 0;
solveEnum(loose, 50, 1, ctx, null, 1, state);
if (!ctx.aborted) throw new Error("node budget should abort");

console.log("oracle checks passed");
