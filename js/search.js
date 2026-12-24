// From-scratch 17-clue search, ported from the earlier C method:
// dig random complete grids to minimal puzzles; exact {-1+1} sideways moves;
// exact {-2+1} reductions; alternative-solution perturbations and re-digging.
//
// An enumeration that hits its solution cap or node budget is incomplete and
// is never used as evidence that a cell+digit is unique.

import {
  EnumCtx,
  State,
  assignCell,
  clueCount,
  puzzleToString,
  solveCount,
  solveEnum,
  solveOne,
  verifySeventeen,
} from "./solver.js";
import { Rng } from "./rng.js";

const POP = new Uint8Array(512);
for (let i = 1; i < 512; i++) {
  let n = 0;
  let x = i;
  while (x) {
    n++;
    x &= x - 1;
  }
  POP[i] = n;
}

function chooseCell(s) {
  let best = -1;
  let bestn = 10;
  for (let i = 0; i < 81; i++) {
    if (!s.val[i]) {
      const n = POP[s.cand[i]];
      if (n < bestn) {
        bestn = n;
        best = i;
        if (n === 2) break;
      }
    }
  }
  return best;
}

function genFullRec(s, rng) {
  if (s.solved === 81) return true;
  const best = chooseCell(s);
  const ds = [];
  for (let m = s.cand[best]; m; m &= m - 1) ds.push(31 - Math.clz32(m & -m));
  rng.shuffle(ds);
  for (let k = 0; k < ds.length; k++) {
    const mark = s.mark();
    if (assignCell(s, best, 1 << ds[k]) && genFullRec(s, rng)) return true;
    s.undo(mark);
  }
  return false;
}

export function genFullGrid(out, rng, state) {
  const s = state || new State();
  s.clear();
  if (!genFullRec(s, rng)) throw new Error("Failed to fill a grid");
  out.set(s.val);
}

export function digToMinimal(p, rng, state) {
  const pos = new Int16Array(81);
  let n = 0;
  for (let i = 0; i < 81; i++) if (p[i]) pos[n++] = i;
  rng.shuffle(pos, n);
  let clues = n;
  const s = state || new State();
  for (let k = 0; k < n; k++) {
    const i = pos[k];
    const saved = p[i];
    p[i] = 0;
    if (solveCount(p, 2, s) === 1) clues--;
    else p[i] = saved;
  }
  return clues;
}

function hashPuzzle(p) {
  // FNV-ish mix; collisions only skip a revisit, they cannot invent a puzzle.
  let h = 0x811c9dc5;
  for (let i = 0; i < 81; i++) {
    h ^= p[i] ? (i + 1) * 16 + p[i] : 0;
    h = Math.imul(h, 0x01000193);
  }
  return h >>> 0;
}

class Pool {
  constructor(cap) {
    this.cap = cap;
    this.items = [];
    this.seen = new Set();
  }

  push(p, score, rng) {
    const h = hashPuzzle(p);
    if (this.seen.has(h)) return;
    this.seen.add(h);
    if (this.seen.size > 200000) this.seen.clear();
    const copy = new Uint8Array(p);
    if (this.items.length < this.cap) {
      this.items.push({ p: copy, score });
      return;
    }
    const idx = rng.int(this.cap);
    if (score <= this.items[idx].score || rng.int(4) === 0) {
      this.items[idx] = { p: copy, score };
    }
  }

  popTournament(rng) {
    if (!this.items.length) return null;
    let best = rng.int(this.items.length);
    let bestScore = this.items[best].score;
    for (let t = 0; t < 3; t++) {
      const cand = rng.int(this.items.length);
      if (this.items[cand].score < bestScore) {
        bestScore = this.items[cand].score;
        best = cand;
      }
    }
    const item = this.items[best];
    this.items[best] = this.items[this.items.length - 1];
    this.items.pop();
    return item.p;
  }

  popRandom(rng) {
    if (!this.items.length) return null;
    const idx = rng.int(this.items.length);
    const item = this.items[idx];
    this.items[idx] = this.items[this.items.length - 1];
    this.items.pop();
    return item.p;
  }
}

// Exact {-2+1} reduction, with optional {-1+1} neighbor collection.
// Returns a reduced puzzle, or null. Incomplete enumerations are ignored.
function analyzeAndReduce(p, clues, solLim1, nodeLim1, solLim2, nodeLim2, pushNeighbors, rng, ctx, state, pools, stats, shouldStop) {
  const pos = new Int16Array(81);
  let n = 0;
  for (let i = 0; i < 81; i++) if (p[i]) pos[n++] = i;
  rng.shuffle(pos, n);

  const work = new Uint8Array(p);
  const ns1 = new Int32Array(n);
  const tight = [];

  for (let a = 0; a < n; a++) {
    if (shouldStop()) return null;
    const ia = pos[a];
    const va = work[ia];
    work[ia] = 0;
    const ns = solveEnum(work, solLim1, nodeLim1, ctx, null, rng.next(), state);
    if (!ctx.aborted) {
      ns1[a] = ns;
      if (ns < solLim2) tight.push(a);
      if (pushNeighbors && ns > 1) {
        let pushed = 0;
        for (let i = 0; i < 81; i++) {
          if (work[i]) continue;
          for (let d = 0; d < 9; d++) {
            if (i === ia && d + 1 === va) continue;
            if (ctx.cnt[i * 9 + d] === 1) {
              const q = new Uint8Array(work);
              q[i] = d + 1;
              if (clues === 18) pools.p18.push(q, ns * 10 + pushed, rng);
              else if (clues === 19) pools.p19.push(q, ns * 10 + pushed, rng);
              pushed++;
            }
          }
        }
      }
    } else {
      ns1[a] = solLim1 + 1000;
    }
    work[ia] = va;
  }

  tight.sort((a, b) => ns1[a] - ns1[b]);

  const drop = new Uint8Array(81);
  for (let ii = 0; ii < tight.length; ii++) {
    const a = tight[ii];
    const ia = pos[a];
    const va = work[ia];
    work[ia] = 0;
    for (let jj = ii + 1; jj < tight.length; jj++) {
      if (shouldStop()) {
        work[ia] = va;
        return null;
      }
      const b = tight[jj];
      if (ns1[a] * ns1[b] > solLim2 * 6) continue;
      const ib = pos[b];
      const vb = work[ib];
      work[ib] = 0;
      stats.pairsTested++;
      const ns = solveEnum(work, solLim2, nodeLim2, ctx, null, rng.next(), state);
      if (!ctx.aborted && ns > 0) {
        stats.pairsExact++;
        for (let i = 0; i < 81; i++) {
          if (work[i]) continue;
          for (let d = 0; d < 9; d++) {
            if (ctx.cnt[i * 9 + d] === 1) {
              drop.set(work);
              drop[i] = d + 1;
              if (solveCount(drop, 2, state) === 1) {
                work[ib] = vb;
                work[ia] = va;
                return drop;
              }
            }
          }
        }
      }
      work[ib] = vb;
    }
    work[ia] = va;
  }
  return null;
}

function perturbAltSol(p, out, kRem, rng, ctx, state) {
  const orig = new Uint8Array(81);
  solveOne(p, orig, state);
  out.set(p);
  const pos = new Int16Array(81);
  let n = 0;
  for (let i = 0; i < 81; i++) if (out[i]) pos[n++] = i;
  rng.shuffle(pos, n);
  if (kRem > n) kRem = n;
  for (let k = 0; k < kRem; k++) out[pos[k]] = 0;

  let ns = solveEnum(out, 120, 8000, ctx, orig, rng.next(), state);
  if (ns === 1 && !ctx.aborted) return digToMinimal(out, rng, state);

  const target = new Uint8Array(81);
  if (ctx.hasAlt > 0) target.set(ctx.altSol);
  else if (ns >= 1) target.set(ctx.firstSol);
  else target.set(orig);

  for (let iter = 0; iter < 12; iter++) {
    const cands = [];
    let bestC = -1;
    let bestCnt = 1e9;
    for (let i = 0; i < 81; i++) {
      if (out[i]) continue;
      const c = ctx.cnt[i * 9 + (target[i] - 1)];
      if (c < ns) {
        cands.push(i);
        if (c < bestCnt) {
          bestCnt = c;
          bestC = i;
        }
      }
    }
    if (!cands.length) break;
    const pick = rng.int(10) < 7 && bestC >= 0 ? bestC : cands[rng.int(cands.length)];
    out[pick] = target[pick];
    ns = solveEnum(out, 120, 4000, ctx, target, rng.next(), state);
    if (ns === 1 && !ctx.aborted) break;
  }
  if (solveCount(out, 2, state) !== 1) {
    const emp = [];
    for (let i = 0; i < 81; i++) if (!out[i]) emp.push(i);
    rng.shuffle(emp);
    for (let k = 0; k < emp.length && solveCount(out, 2, state) !== 1; k++) {
      out[emp[k]] = target[emp[k]];
    }
  }
  return digToMinimal(out, rng, state);
}

export function createStats() {
  return {
    best: 81,
    checked18: 0,
    checked19: 0,
    pairsTested: 0,
    pairsExact: 0,
    steps: 0,
  };
}

// Search until a verified 17-clue puzzle is found or shouldStop() is true.
// onProgress is called with stats. Returns { puzzle, solution, stats } or null.
export function searchSeventeen(options = {}) {
  const seed = options.seed ?? 1n;
  const stream = options.stream ?? 1;
  const shouldStop = options.shouldStop || (() => false);
  const onProgress = options.onProgress || (() => {});
  const rng = new Rng(seed, stream);
  const state = new State();
  const ctx = new EnumCtx();
  const pools = { p18: new Pool(4096), p19: new Pool(1024) };
  const stats = createStats();
  const started = Date.now();
  let lastProgress = 0;

  const report = (clues, puzzle) => {
    if (clues < stats.best) {
      // Only record a new best after a complete uniqueness check.
      if (clues <= 20 && solveCount(puzzle, 2, state) !== 1) return;
      stats.best = clues;
    }
    const now = Date.now();
    if (now - lastProgress > 200) {
      lastProgress = now;
      onProgress({ ...stats, elapsedMs: now - started });
    }
  };

  while (!shouldStop()) {
    let cur = new Uint8Array(81);
    let curK;
    const forceFresh = rng.int(10) < 3;
    const from18 = !forceFresh && pools.p18.popTournament(rng);
    const from19 = !from18 && !forceFresh && pools.p19.popRandom(rng);
    if (from18) {
      cur = from18;
      curK = 18;
    } else if (from19) {
      cur = from19;
      curK = 19;
    } else {
      genFullGrid(cur, rng, state);
      curK = digToMinimal(cur, rng, state);
    }

    let stale = 0;
    while (!shouldStop() && stale < 20) {
      stats.steps++;
      report(curK, cur);

      if (curK === 18) {
        stats.checked18++;
        const next = analyzeAndReduce(cur, 18, 250, 4000, 300, 5000, true, rng, ctx, state, pools, stats, shouldStop);
        if (next) {
          const nk = digToMinimal(next, rng, state);
          report(nk, next);
          if (nk <= 17) {
            const verified = acceptSeventeen(next, state);
            if (verified) return finish(verified, stats, started);
          }
        }
        for (let t = 0; t < 2 && !shouldStop(); t++) {
          const cand = new Uint8Array(81);
          const ck = perturbAltSol(cur, cand, 2 + (t & 1), rng, ctx, state);
          if (ck <= 17) {
            report(ck, cand);
            const verified = acceptSeventeen(cand, state);
            if (verified) return finish(verified, stats, started);
          } else if (ck === 18) pools.p18.push(cand, 500, rng);
          else if (ck === 19) pools.p19.push(cand, 500, rng);
        }
        break;
      }

      if (curK === 19) {
        stats.checked19++;
        const next = analyzeAndReduce(cur, 19, 150, 2500, 150, 2500, true, rng, ctx, state, pools, stats, shouldStop);
        if (next) {
          const nk = digToMinimal(next, rng, state);
          cur = new Uint8Array(next);
          curK = nk;
          stale = 0;
          if (curK <= 17) {
            const verified = acceptSeventeen(cur, state);
            if (verified) return finish(verified, stats, started);
          }
          continue;
        }
        let improved = false;
        for (let t = 0; t < 2; t++) {
          const cand = new Uint8Array(81);
          const ck = perturbAltSol(cur, cand, 2 + rng.int(2), rng, ctx, state);
          if (ck < curK) {
            cur = cand;
            curK = ck;
            stale = 0;
            improved = true;
            if (curK <= 17) {
              const verified = acceptSeventeen(cur, state);
              if (verified) return finish(verified, stats, started);
            }
            break;
          } else if (ck === 19) pools.p19.push(cand, 500, rng);
        }
        if (!improved) break;
        continue;
      }

      if (curK <= 17) {
        const verified = acceptSeventeen(cur, state);
        if (verified) return finish(verified, stats, started);
        // A claimed 17 that fails verification is discarded; keep searching.
        stale++;
        continue;
      }

      const next = new Uint8Array(81);
      if (curK <= 21) {
        const reduced = analyzeAndReduce(cur, curK, 100, 1500, 100, 1500, false, rng, ctx, state, pools, stats, shouldStop);
        if (reduced) {
          const nk = digToMinimal(reduced, rng, state);
          cur = new Uint8Array(reduced);
          curK = nk;
          stale = 0;
          continue;
        }
      }
      const kRem = curK >= 23 ? 2 + rng.int(3) : 2 + rng.int(2);
      const ck = perturbAltSol(cur, next, kRem, rng, ctx, state);
      if (ck < curK) {
        cur = new Uint8Array(next);
        curK = ck;
        stale = 0;
      } else if (ck === curK && rng.int(3) === 0) {
        cur = new Uint8Array(next);
        stale++;
      } else {
        stale++;
      }
    }
  }
  return null;
}

function acceptSeventeen(puzzle, state) {
  const check = verifySeventeen(puzzle, state);
  if (!check.ok) return null;
  return { puzzle: new Uint8Array(puzzle), solution: check.solution, check };
}

function finish(verified, stats, started) {
  stats.best = 17;
  return {
    puzzle: verified.puzzle,
    solution: verified.solution,
    puzzleString: puzzleToString(verified.puzzle),
    solutionString: puzzleToString(verified.solution),
    stats: { ...stats, elapsedMs: Date.now() - started },
  };
}

export { clueCount, puzzleToString };
