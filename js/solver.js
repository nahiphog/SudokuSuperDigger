// Fast classic 9x9 Sudoku solver: bitmasks, naked singles, hidden singles.
// Solution enumeration reports whether it finished. A node-budget cutoff is
// never treated as a complete count.

export const ALL = 0x1ff;

export const PEERS = new Uint8Array(81 * 20);
export const UNITS = new Uint8Array(27 * 9);

(function initTables() {
  for (let i = 0; i < 81; i++) {
    const r = (i / 9) | 0;
    const c = i % 9;
    const b = ((r / 3) | 0) * 3 + ((c / 3) | 0);
    let k = 0;
    for (let j = 0; j < 81; j++) {
      if (j === i) continue;
      const r2 = (j / 9) | 0;
      const c2 = j % 9;
      const b2 = ((r2 / 3) | 0) * 3 + ((c2 / 3) | 0);
      if (r === r2 || c === c2 || b === b2) PEERS[i * 20 + k++] = j;
    }
  }
  for (let u = 0; u < 9; u++) {
    for (let k = 0; k < 9; k++) {
      UNITS[u * 9 + k] = u * 9 + k;
      UNITS[(9 + u) * 9 + k] = k * 9 + u;
      UNITS[(18 + u) * 9 + k] =
        ((u / 3) | 0) * 27 + (u % 3) * 3 + ((k / 3) | 0) * 9 + (k % 3);
    }
  }
})();

const POP = new Uint8Array(512);
const CTZ = new Uint8Array(512);
for (let i = 1; i < 512; i++) {
  let n = 0;
  let x = i;
  while (x) {
    n++;
    x &= x - 1;
  }
  POP[i] = n;
  CTZ[i] = 31 - Math.clz32(i & -i);
}

export function popcnt(x) {
  return POP[x];
}

export function clueCount(p) {
  let n = 0;
  for (let i = 0; i < 81; i++) if (p[i]) n++;
  return n;
}

export function puzzleToString(p) {
  let s = "";
  for (let i = 0; i < 81; i++) s += p[i] ? String(p[i]) : ".";
  return s;
}

export function stringToPuzzle(s) {
  if (typeof s !== "string" || s.length !== 81) {
    throw new Error("Puzzle string must be 81 characters");
  }
  const p = new Uint8Array(81);
  for (let i = 0; i < 81; i++) {
    const ch = s[i];
    if (ch === "." || ch === "0") p[i] = 0;
    else if (ch >= "1" && ch <= "9") p[i] = ch.charCodeAt(0) - 48;
    else throw new Error("Invalid puzzle character");
  }
  return p;
}

export function isValidGrid(g) {
  for (let u = 0; u < 27; u++) {
    let seen = 0;
    for (let k = 0; k < 9; k++) {
      const d = g[UNITS[u * 9 + k]];
      if (d < 1 || d > 9) return false;
      const bit = 1 << (d - 1);
      if (seen & bit) return false;
      seen |= bit;
    }
  }
  return true;
}

export function givensMatch(puzzle, solution) {
  for (let i = 0; i < 81; i++) {
    if (puzzle[i] && puzzle[i] !== solution[i]) return false;
  }
  return true;
}

// Mutable search state with an undo trail so recursion does not copy boards.
export class State {
  constructor() {
    this.cand = new Uint16Array(81);
    this.val = new Uint8Array(81);
    this.solved = 0;
    this.trailCell = new Int16Array(4096);
    this.trailCand = new Uint16Array(4096);
    this.trailAssign = new Uint8Array(4096);
    this.trailLen = 0;
    this.queue = new Uint8Array(128);
  }

  clear() {
    this.cand.fill(ALL);
    this.val.fill(0);
    this.solved = 0;
    this.trailLen = 0;
  }

  mark() {
    return this.trailLen;
  }

  undo(mark) {
    while (this.trailLen > mark) {
      this.trailLen--;
      const cell = this.trailCell[this.trailLen];
      this.cand[cell] = this.trailCand[this.trailLen];
      if (this.trailAssign[this.trailLen]) {
        this.val[cell] = 0;
        this.solved--;
      }
    }
  }

  note(cell, assign) {
    if (this.trailLen >= this.trailCell.length) this.grow();
    const i = this.trailLen++;
    this.trailCell[i] = cell;
    this.trailCand[i] = this.cand[cell];
    this.trailAssign[i] = assign;
  }

  grow() {
    const n = this.trailCell.length * 2;
    const cell = new Int16Array(n);
    const cand = new Uint16Array(n);
    const assign = new Uint8Array(n);
    cell.set(this.trailCell);
    cand.set(this.trailCand);
    assign.set(this.trailAssign);
    this.trailCell = cell;
    this.trailCand = cand;
    this.trailAssign = assign;
  }
}

export function assignCell(s, i, bit) {
  if (s.val[i]) return s.cand[i] === bit;
  if ((s.cand[i] & bit) === 0) return false;

  s.note(i, 1);
  s.cand[i] = bit;
  s.val[i] = CTZ[bit] + 1;
  s.solved++;

  const q = s.queue;
  let qh = 0;
  let qt = 0;
  q[qt++] = i;

  while (qh < qt) {
    const c = q[qh++];
    const b = s.cand[c];
    const nb = ~b & ALL;
    const base = c * 20;
    for (let k = 0; k < 20; k++) {
      const p = PEERS[base + k];
      let m = s.cand[p];
      if (m & b) {
        m &= nb;
        if (m === 0) return false;
        if (m !== s.cand[p]) {
          s.note(p, 0);
          s.cand[p] = m;
          if ((m & (m - 1)) === 0 && !s.val[p]) {
            s.note(p, 1);
            s.val[p] = CTZ[m] + 1;
            s.solved++;
            q[qt++] = p;
          }
        }
      }
    }
  }
  return true;
}

export function propagateHidden(s) {
  for (;;) {
    let changed = 0;
    for (let u = 0; u < 27; u++) {
      let once = 0;
      let twice = 0;
      let done = 0;
      const base = u * 9;
      for (let k = 0; k < 9; k++) {
        const c = UNITS[base + k];
        const m = s.cand[c];
        if (s.val[c]) done |= m;
        else {
          twice |= once & m;
          once |= m;
        }
      }
      if (((done | once) & ALL) !== ALL) return false;
      let singles = once & ~twice & ~done & ALL;
      while (singles) {
        const low = singles & -singles;
        singles &= singles - 1;
        for (let k = 0; k < 9; k++) {
          const c = UNITS[base + k];
          if (!s.val[c] && s.cand[c] & low) {
            if (!assignCell(s, c, low)) return false;
            changed = 1;
            break;
          }
        }
      }
    }
    if (!changed || s.solved === 81) return true;
  }
}

export function initState(s, p) {
  s.clear();
  for (let i = 0; i < 81; i++) {
    if (p[i]) {
      if (!assignCell(s, i, 1 << (p[i] - 1))) return false;
    }
  }
  return true;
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

function countRec(s, limit) {
  if (s.solved === 81) return 1;
  const mark = s.mark();
  if (!propagateHidden(s)) {
    s.undo(mark);
    return 0;
  }
  if (s.solved === 81) {
    s.undo(mark);
    return 1;
  }
  const best = chooseCell(s);
  let m = s.cand[best];
  let cnt = 0;
  while (m) {
    const bit = m & -m;
    m &= m - 1;
    const branch = s.mark();
    if (assignCell(s, best, bit)) {
      cnt += countRec(s, limit - cnt);
      if (cnt >= limit) {
        s.undo(branch);
        s.undo(mark);
        return cnt;
      }
    }
    s.undo(branch);
  }
  s.undo(mark);
  return cnt;
}

// Complete count, stopped early only after `limit` solutions are found.
export function solveCount(p, limit, state) {
  const s = state || new State();
  if (!initState(s, p)) return 0;
  return countRec(s, limit);
}

export class EnumCtx {
  constructor() {
    this.limit = 0;
    this.maxNodes = 0;
    this.nodes = 0;
    this.aborted = false;
    this.nSols = 0;
    this.cnt = new Uint16Array(81 * 9);
    this.firstSol = new Uint8Array(81);
    this.altSol = new Uint8Array(81);
    this.hasAlt = 0;
    this.origSol = null;
    this.randState = 1;
  }
}

function enumRec(s, ctx) {
  if (ctx.aborted) return;
  if (++ctx.nodes > ctx.maxNodes) {
    ctx.aborted = true;
    return;
  }
  const mark = s.mark();
  if (s.solved < 81) {
    if (!propagateHidden(s)) {
      s.undo(mark);
      return;
    }
  }
  if (s.solved === 81) {
    ctx.nSols++;
    for (let i = 0; i < 81; i++) ctx.cnt[i * 9 + (s.val[i] - 1)]++;
    if (ctx.nSols === 1) ctx.firstSol.set(s.val);
    if (ctx.origSol) {
      let same = true;
      for (let i = 0; i < 81; i++) {
        if (s.val[i] !== ctx.origSol[i]) {
          same = false;
          break;
        }
      }
      if (!same) {
        ctx.hasAlt++;
        ctx.randState = (Math.imul(ctx.randState, 1664525) + 1013904223) >>> 0;
        if (ctx.hasAlt === 1 || ctx.randState % ctx.hasAlt === 0) {
          ctx.altSol.set(s.val);
        }
      }
    }
    if (ctx.nSols >= ctx.limit) ctx.aborted = true;
    s.undo(mark);
    return;
  }
  const best = chooseCell(s);
  let m = s.cand[best];
  while (m) {
    const bit = m & -m;
    m &= m - 1;
    const branch = s.mark();
    if (assignCell(s, best, bit)) {
      enumRec(s, ctx);
      if (ctx.aborted) {
        s.undo(branch);
        s.undo(mark);
        return;
      }
    }
    s.undo(branch);
  }
  s.undo(mark);
}

// Returns nSols. The count is exact only when ctx.aborted is false.
// Hitting the solution cap or the node budget sets aborted.
export function solveEnum(p, limit, maxNodes, ctx, origSol, rseed, state) {
  ctx.limit = limit;
  ctx.maxNodes = maxNodes;
  ctx.nodes = 0;
  ctx.aborted = false;
  ctx.nSols = 0;
  ctx.hasAlt = 0;
  ctx.origSol = origSol || null;
  ctx.randState = rseed >>> 0 || 1;
  ctx.cnt.fill(0);
  const s = state || new State();
  if (!initState(s, p)) return 0;
  enumRec(s, ctx);
  return ctx.nSols;
}

export function solveOne(p, sol, state) {
  const ctx = new EnumCtx();
  const n = solveEnum(p, 1, 1_000_000, ctx, null, 1, state);
  if (n >= 1 && sol) sol.set(ctx.firstSol);
  return n >= 1;
}

// Explicit uniqueness check used before any puzzle is shown.
// complete is false only if the search could not finish, which must not
// be treated as a unique puzzle.
export function verifyUnique(p, state) {
  const clues = clueCount(p);
  const s = state || new State();
  if (!initState(s, p)) {
    return { clues, solutions: 0, unique: false, complete: true, solution: null };
  }
  const solutions = countRec(s, 2);
  let solution = null;
  if (solutions === 1) {
    solution = new Uint8Array(81);
    if (!solveOne(p, solution, s)) {
      return { clues, solutions: 0, unique: false, complete: true, solution: null };
    }
    if (!isValidGrid(solution) || !givensMatch(p, solution)) {
      return { clues, solutions, unique: false, complete: true, solution: null };
    }
  }
  return {
    clues,
    solutions,
    unique: solutions === 1,
    complete: true,
    solution,
  };
}

export function verifySeventeen(p, state) {
  const result = verifyUnique(p, state);
  result.ok =
    result.complete &&
    result.unique &&
    result.clues === 17 &&
    result.solution !== null;
  return result;
}
