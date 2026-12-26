// 9x9 Disjoint Grids Sudoku: two classic grids linked by A[r,c] != B[r,c].
// 162-character encoding: Grid A row-major, then Grid B row-major.

export const DISJOINT_GRIDS_SIZE = 162;

const UNIT_CELLS = Array.from({ length: 54 }, () => []);
const CELL_UNITS = Array.from({ length: 162 }, () => []);
const CELL_UNIT_MASK = new BigUint64Array(162);
const PEERS = Array.from({ length: 162 }, () => []);
const TWIN = Array.from({ length: 162 }, (_, i) => (i < 81 ? i + 81 : i - 81));

for (let side = 0; side < 2; side++) {
  const cbase = side * 81;
  const ubase = side * 27;
  for (let r = 0; r < 9; r++) {
    for (let c = 0; c < 9; c++) UNIT_CELLS[ubase + r][c] = cbase + r * 9 + c;
  }
  for (let c = 0; c < 9; c++) {
    for (let r = 0; r < 9; r++) UNIT_CELLS[ubase + 9 + c][r] = cbase + r * 9 + c;
  }
  for (let b = 0; b < 9; b++) {
    const br = Math.floor(b / 3) * 3;
    const bc = (b % 3) * 3;
    let k = 0;
    for (let dr = 0; dr < 3; dr++) {
      for (let dc = 0; dc < 3; dc++) UNIT_CELLS[ubase + 18 + b][k++] = cbase + (br + dr) * 9 + (bc + dc);
    }
  }
}
for (let i = 0; i < 162; i++) {
  const side = (i / 81) | 0;
  const rem = i % 81;
  const r = (rem / 9) | 0;
  const c = rem % 9;
  const b = ((r / 3) | 0) * 3 + ((c / 3) | 0);
  const ubase = side * 27;
  CELL_UNITS[i][0] = ubase + r;
  CELL_UNITS[i][1] = ubase + 9 + c;
  CELL_UNITS[i][2] = ubase + 18 + b;
  CELL_UNIT_MASK[i] = (1n << BigInt(CELL_UNITS[i][0])) | (1n << BigInt(CELL_UNITS[i][1])) | (1n << BigInt(CELL_UNITS[i][2]));
  const seen = new Uint8Array(162);
  seen[i] = 1;
  for (let ui = 0; ui < 3; ui++) {
    const unit = UNIT_CELLS[CELL_UNITS[i][ui]];
    for (let k = 0; k < 9; k++) {
      const p = unit[k];
      if (!seen[p]) {
        seen[p] = 1;
        PEERS[i].push(p);
      }
    }
  }
  PEERS[i].push(TWIN[i]);
}

function popcnt16(x) {
  let n = 0;
  let v = x;
  while (v) {
    n++;
    v &= v - 1;
  }
  return n;
}

function ctz16(x) {
  let n = 0;
  let v = x;
  while (v && (v & 1) === 0) {
    v >>= 1;
    n++;
  }
  return n;
}

function ctz64(x) {
  let n = 0;
  let v = x;
  while (v && (v & 1n) === 0n) {
    v >>= 1n;
    n++;
  }
  return n;
}

export function disjointGridsTwin(index) {
  return TWIN[index];
}

export function disjointGridsClueCount(puzzle) {
  let n = 0;
  for (let i = 0; i < 162; i++) if (puzzle[i]) n++;
  return n;
}

export function disjointGridsClueSplit(puzzle) {
  let a = 0;
  let b = 0;
  for (let i = 0; i < 81; i++) if (puzzle[i]) a++;
  for (let i = 81; i < 162; i++) if (puzzle[i]) b++;
  return { a, b, total: a + b };
}

export function disjointGridsPuzzleToString(puzzle) {
  let text = "";
  for (let i = 0; i < 162; i++) text += puzzle[i] ? String(puzzle[i]) : ".";
  return text;
}

export function disjointGridsStringToPuzzle(text) {
  const raw = String(text || "").replace(/\s+/g, "");
  if (raw.length !== 162) throw new Error("Disjoint Grids puzzle must be 162 characters");
  const puzzle = new Uint8Array(162);
  for (let i = 0; i < 162; i++) {
    const ch = raw[i];
    if (ch === "." || ch === "0") puzzle[i] = 0;
    else if (ch >= "1" && ch <= "9") puzzle[i] = ch.charCodeAt(0) - 48;
    else throw new Error("Invalid Disjoint Grids character");
  }
  return puzzle;
}

function cloneState(st) {
  return {
    cand: st.cand.slice(),
    val: st.val.slice(),
    dirty: st.dirty,
    unplaced: st.unplaced,
  };
}

function assignCell(st, c, d, q) {
  const bit = 1 << (d - 1);
  if (!(st.cand[c] & bit)) return false;
  if (st.val[c]) return st.val[c] === d;
  st.val[c] = d;
  st.cand[c] = bit;
  st.unplaced--;
  st.dirty |= CELL_UNIT_MASK[c];
  const peers = PEERS[c];
  for (let k = 0; k < peers.length; k++) {
    const p = peers[k];
    if (st.cand[p] & bit) {
      const nm = st.cand[p] & ~bit;
      if (!nm) return false;
      st.cand[p] = nm;
      st.dirty |= CELL_UNIT_MASK[p];
      if (!st.val[p] && (nm & (nm - 1)) === 0) q.push(p);
    }
  }
  return true;
}

function propagate(st, q) {
  let qh = 0;
  for (;;) {
    while (qh < q.length) {
      const c = q[qh++];
      if (!st.val[c]) {
        const m = st.cand[c];
        if (!m) return false;
        if ((m & (m - 1)) === 0) {
          if (!assignCell(st, c, ctz16(m) + 1, q)) return false;
        }
      }
    }
    if (!st.dirty) return true;
    const u = ctz64(st.dirty);
    st.dirty &= st.dirty - 1n;
    let seen = 0;
    let multi = 0;
    let placed = 0;
    const uc = UNIT_CELLS[u];
    for (let k = 0; k < 9; k++) {
      const c = uc[k];
      const m = st.cand[c];
      multi |= seen & m;
      seen |= m;
      if (st.val[c]) placed |= m;
    }
    if (seen !== 0x1ff) return false;
    const hiddens = seen & ~multi & ~placed;
    if (hiddens) {
      for (let k = 0; k < 9; k++) {
        const c = uc[k];
        if (!st.val[c] && st.cand[c] & hiddens) {
          const h = st.cand[c] & hiddens;
          if (h & (h - 1)) return false;
          if (!assignCell(st, c, ctz16(h) + 1, q)) return false;
        }
      }
    }
  }
}

function startState(puzzle) {
  const st = {
    cand: new Uint16Array(162),
    val: new Uint8Array(162),
    dirty: 0n,
    unplaced: 162,
  };
  for (let i = 0; i < 162; i++) st.cand[i] = 0x1ff;
  const q = [];
  for (let i = 0; i < 162; i++) {
    if (!puzzle[i]) continue;
    if (!assignCell(st, i, puzzle[i], q)) return null;
  }
  if (!propagate(st, q)) return null;
  return st;
}

function search(st, limit, found) {
  if (st.unplaced === 0) {
    found.push(st.val.slice());
    return;
  }
  let best = -1;
  let bestCount = 10;
  for (let i = 0; i < 162; i++) {
    if (st.val[i]) continue;
    const count = popcnt16(st.cand[i]);
    if (count < bestCount) {
      best = i;
      bestCount = count;
      if (count === 2) break;
    }
  }
  let mask = st.cand[best];
  while (mask && found.length < limit) {
    const d = ctz16(mask) + 1;
    mask &= mask - 1;
    const next = cloneState(st);
    const q = [];
    if (assignCell(next, best, d, q) && propagate(next, q)) search(next, limit, found);
  }
}

export function solveDisjointGrids(puzzle) {
  const state = startState(puzzle);
  if (!state) return null;
  const found = [];
  search(state, 1, found);
  return found[0] || null;
}

export function verifyDisjointGrids(puzzle) {
  const clues = disjointGridsClueCount(puzzle);
  const state = startState(puzzle);
  if (!state) return { clues, solutions: 0, unique: false, complete: true, solution: null, ok: false };
  const found = [];
  search(state, 2, found);
  const solution = found.length === 1 ? found[0] : null;
  return {
    clues,
    solutions: found.length,
    unique: found.length === 1,
    complete: true,
    solution,
    ok: Boolean(solution),
  };
}

export function disjointGridsSolutionFits(puzzle, solution) {
  for (let u = 0; u < 54; u++) {
    let seen = 0;
    for (let k = 0; k < 9; k++) {
      const digit = solution[UNIT_CELLS[u][k]];
      if (digit < 1 || digit > 9) return false;
      const bit = 1 << (digit - 1);
      if (seen & bit) return false;
      seen |= bit;
    }
  }
  for (let i = 0; i < 81; i++) if (solution[i] === solution[i + 81]) return false;
  for (let i = 0; i < 162; i++) {
    if (puzzle[i] && puzzle[i] !== solution[i]) return false;
  }
  return true;
}
