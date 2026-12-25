// Uniqueness checks for the thirteen additional diagonalize-my-sudoku variants.
// Counts are complete: there is no node budget that could hide a second solution.

const ALL = 0x1ff;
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

export const EXTRA_VARIANTS = [
  "one-of-each",
  "double-diagonal",
  "hashtag",
  "anti-king",
  "anti-knight",
  "anti-king-and-anti-knight",
  "anti-knight-or-anti-king",
  "entropy",
  "anti-battenburg",
  "windoku",
  "anti-windoku",
  "non-consecutive",
  "disjoint-groups",
];

const EXTRA_SET = new Set(EXTRA_VARIANTS);

export function isExtraVariant(variant) {
  return EXTRA_SET.has(variant);
}

const DIAG = [0, 10, 20, 30, 40, 50, 60, 70, 80];
const ANTI = [8, 16, 24, 32, 40, 48, 56, 64, 72];

// Engine `ut`: four grey 8-cell diagonals. Each contains eight distinct digits.
export const DOUBLE_DIAGONAL = [
  [1, 11, 21, 31, 41, 51, 61, 71],
  [9, 19, 29, 39, 49, 59, 69, 79],
  [63, 55, 47, 39, 31, 23, 15, 7],
  [73, 65, 57, 49, 41, 33, 25, 17],
];

// Engine `Wt`: four stepped 9-cell hashtag lines.
export const HASHTAG = [
  [18, 19, 20, 30, 31, 32, 42, 43, 44],
  [36, 37, 38, 48, 49, 50, 60, 61, 62],
  [4, 13, 22, 30, 39, 48, 56, 65, 74],
  [6, 15, 24, 32, 41, 50, 58, 67, 76],
];

// Engine `Me`: the four shaded 3x3 windows.
export const WINDOKU_WINDOWS = [
  [10, 11, 12, 19, 20, 21, 28, 29, 30],
  [14, 15, 16, 23, 24, 25, 32, 33, 34],
  [46, 47, 48, 55, 56, 57, 64, 65, 66],
  [50, 51, 52, 59, 60, 61, 68, 69, 70],
];

// Engine `rn`: five houses implied by the shaded windows. Solver `Ce` is Me plus rn.
const WINDOKU_DERIVED = [
  [1, 2, 3, 37, 38, 39, 73, 74, 75],
  [5, 6, 7, 41, 42, 43, 77, 78, 79],
  [9, 13, 17, 18, 22, 26, 27, 31, 35],
  [45, 49, 53, 54, 58, 62, 63, 67, 71],
  [0, 4, 8, 36, 40, 44, 72, 76, 80],
];

export const WINDOKU_HOUSES = [...WINDOKU_WINDOWS, ...WINDOKU_DERIVED];

// Engine `it`: cells in the same relative position of each 3x3 box.
export const DISJOINT = Array.from({ length: 9 }, (_, i) =>
  Array.from({ length: 9 }, (_, a) => (Math.floor(a / 3) * 3 + Math.floor(i / 3)) * 9 + (a % 3) * 3 + (i % 3))
);

const WINDOWS_2X2 = [];
for (let r = 0; r < 8; r++) {
  for (let c = 0; c < 8; c++) {
    const i = r * 9 + c;
    WINDOWS_2X2.push([i, i + 1, i + 9, i + 10]);
  }
}

const WINDOWS_OF = Array.from({ length: 81 }, (_, cell) => WINDOWS_2X2.filter((window) => window.includes(cell)));
const SHADED_OF = Array.from({ length: 81 }, (_, cell) => WINDOKU_WINDOWS.filter((region) => region.includes(cell)));

const KING = Array.from({ length: 81 }, (_, i) => {
  const r = (i / 9) | 0;
  const c = i % 9;
  const list = [];
  if (r > 0 && c > 0) list.push(i - 10);
  if (r > 0 && c < 8) list.push(i - 8);
  if (r < 8 && c > 0) list.push(i + 8);
  if (r < 8 && c < 8) list.push(i + 10);
  return list;
});

const KNIGHT = Array.from({ length: 81 }, (_, i) => {
  const r = (i / 9) | 0;
  const c = i % 9;
  const list = [];
  for (const [dr, dc] of [
    [-2, -1],
    [-2, 1],
    [-1, -2],
    [-1, 2],
    [1, -2],
    [1, 2],
    [2, -1],
    [2, 1],
  ]) {
    const rr = r + dr;
    const cc = c + dc;
    if (rr >= 0 && rr < 9 && cc >= 0 && cc < 9) list.push(rr * 9 + cc);
  }
  return list;
});

const ORTH = Array.from({ length: 81 }, (_, i) => {
  const r = (i / 9) | 0;
  const c = i % 9;
  const list = [];
  if (r > 0) list.push(i - 9);
  if (r < 8) list.push(i + 9);
  if (c > 0) list.push(i - 1);
  if (c < 8) list.push(i + 1);
  return list;
});

const BAND = [0x007, 0x038, 0x1c0];
const ODD = 0x155;
const EVEN = 0x0aa;

function classicUnits() {
  const units = [];
  for (let u = 0; u < 9; u++) {
    const row = [];
    const col = [];
    const box = [];
    for (let k = 0; k < 9; k++) {
      row.push(u * 9 + k);
      col.push(k * 9 + u);
      box.push(((u / 3) | 0) * 27 + (u % 3) * 3 + ((k / 3) | 0) * 9 + (k % 3));
    }
    units.push(row, col, box);
  }
  return units;
}

const CLASSIC = classicUnits();

function modelFor(kind) {
  const houses = CLASSIC.map((unit) => unit.slice());
  const peersExtra = [];
  const flags = {
    king: false,
    knight: false,
    nonconsec: false,
    entropy: false,
    battenburg: false,
    antiwindoku: false,
    antiDiag: null,
  };
  if (kind === "double-diagonal") {
    for (const line of DOUBLE_DIAGONAL) peersExtra.push(line);
  } else if (kind === "hashtag") {
    for (const line of HASHTAG) houses.push(line.slice());
  } else if (kind === "windoku") {
    for (const house of WINDOKU_HOUSES) houses.push(house.slice());
  } else if (kind === "disjoint-groups") {
    for (const group of DISJOINT) houses.push(group.slice());
  } else if (kind === "anti-king" || kind === "anti-king-and-anti-knight") {
    flags.king = true;
  } else if (kind === "anti-knight") {
    flags.knight = true;
  }
  if (kind === "anti-king-and-anti-knight") flags.knight = true;
  if (kind === "non-consecutive") flags.nonconsec = true;
  if (kind === "entropy") flags.entropy = true;
  if (kind === "anti-battenburg") flags.battenburg = true;
  if (kind === "anti-windoku") flags.antiwindoku = true;
  if (kind === "one-main") {
    houses.push(DIAG.slice());
    flags.antiDiag = ANTI;
  } else if (kind === "one-anti") {
    houses.push(ANTI.slice());
    flags.antiDiag = DIAG;
  }

  const peers = [];
  for (let i = 0; i < 81; i++) {
    const seen = new Set();
    for (const house of houses) {
      if (!house.includes(i)) continue;
      for (const cell of house) if (cell !== i) seen.add(cell);
    }
    for (const line of peersExtra) {
      if (!line.includes(i)) continue;
      for (const cell of line) if (cell !== i) seen.add(cell);
    }
    if (flags.king) for (const cell of KING[i]) seen.add(cell);
    if (flags.knight) for (const cell of KNIGHT[i]) seen.add(cell);
    peers.push([...seen]);
  }
  return { peers, houses, flags };
}

const MODELS = new Map();
function getModel(kind) {
  let model = MODELS.get(kind);
  if (!model) {
    model = modelFor(kind);
    MODELS.set(kind, model);
  }
  return model;
}

class State {
  constructor(model) {
    this.model = model;
    this.cand = new Uint16Array(81);
    this.val = new Uint8Array(81);
    this.solved = 0;
    this.trailCell = new Int16Array(8192);
    this.trailCand = new Uint16Array(8192);
    this.trailAssign = new Uint8Array(8192);
    this.trailLen = 0;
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
    if (this.trailLen >= this.trailCell.length) {
      const n = this.trailCell.length * 2;
      const cellArr = new Int16Array(n);
      const cand = new Uint16Array(n);
      const assignArr = new Uint8Array(n);
      cellArr.set(this.trailCell);
      cand.set(this.trailCand);
      assignArr.set(this.trailAssign);
      this.trailCell = cellArr;
      this.trailCand = cand;
      this.trailAssign = assignArr;
    }
    const i = this.trailLen++;
    this.trailCell[i] = cell;
    this.trailCand[i] = this.cand[cell];
    this.trailAssign[i] = assign;
  }
}

function assignCell(s, i, bit) {
  if (s.val[i]) return s.cand[i] === bit;
  if ((s.cand[i] & bit) === 0) return false;
  s.note(i, 1);
  s.cand[i] = bit;
  s.val[i] = CTZ[bit] + 1;
  s.solved++;
  const queue = [i];
  for (let qh = 0; qh < queue.length; qh++) {
    const c = queue[qh];
    const b = s.cand[c];
    const nb = ~b & ALL;
    const peers = s.model.peers[c];
    for (let k = 0; k < peers.length; k++) {
      const p = peers[k];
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
            queue.push(p);
          }
        }
      }
    }
  }
  return true;
}

function narrow(s, cell, mask) {
  const m = s.cand[cell] & mask;
  if (!m) return false;
  if (m === s.cand[cell]) return true;
  if ((m & (m - 1)) === 0) return assignCell(s, cell, m);
  s.note(cell, 0);
  s.cand[cell] = m;
  return true;
}

function antiProp(s, diagonal) {
  let placed = 0;
  for (let k = 0; k < 9; k++) if (s.val[diagonal[k]]) placed |= s.cand[diagonal[k]];
  const np = POP[placed];
  if (np > 3) return false;
  if (np === 3) {
    for (let k = 0; k < 9; k++) {
      if (!narrow(s, diagonal[k], placed)) return false;
    }
  }
  for (let bit = 1; bit <= 0x100; bit <<= 1) {
    if ((placed & bit) === 0) continue;
    for (let t = 0; t < 3; t++) {
      let present = 0;
      let where = -1;
      let nw = 0;
      for (let k = 0; k < 3; k++) {
        const cell = diagonal[3 * t + k];
        if (s.val[cell]) {
          if (s.cand[cell] === bit) present = 1;
        } else if (s.cand[cell] & bit) {
          nw++;
          where = cell;
        }
      }
      if (present) continue;
      if (nw === 0) return false;
      if (nw === 1 && !assignCell(s, where, bit)) return false;
    }
  }
  return true;
}

function neighborMask(s, cell, neighbors, consec) {
  let mask = ALL;
  for (const other of neighbors) {
    if (!s.val[other]) continue;
    const digit = s.val[other];
    if (consec) {
      if (digit > 1) mask &= ~(1 << (digit - 2));
      if (digit < 9) mask &= ~(1 << digit);
    } else {
      mask &= ~(1 << (digit - 1));
    }
  }
  return mask;
}

function entropyMask(s, cell) {
  let mask = ALL;
  for (const window of WINDOWS_OF[cell]) {
    let bands = 0;
    let empty = 0;
    for (const other of window) {
      if (other === cell) continue;
      if (s.val[other]) bands |= BAND[((s.val[other] - 1) / 3) | 0];
      else empty++;
    }
    for (let p = 0; p < 3; p++) {
      let missing = 0;
      for (let z = 0; z < 3; z++) if (z !== p && (bands & BAND[z]) === 0) missing++;
      if (missing > empty) mask &= ~BAND[p];
    }
  }
  return mask;
}

function battenburgMask(s, cell) {
  let mask = ALL;
  for (const window of WINDOWS_OF[cell]) {
    const diagonals = [
      [window[0], window[3]],
      [window[1], window[2]],
    ];
    for (let side = 0; side < 2; side++) {
      const own = diagonals[side];
      const other = diagonals[1 - side];
      if (!own.includes(cell)) continue;
      const mate = own[0] === cell ? own[1] : own[0];
      if (!s.val[mate]) continue;
      const parity = s.val[mate] % 2 ? 0 : 1;
      if (other.every((item) => s.val[item] && (s.val[item] % 2 ? 0 : 1) === 1 - parity)) {
        mask &= ~(parity === 0 ? ODD : EVEN);
      }
    }
  }
  return mask;
}

function antiWindokuMask(s, cell) {
  let mask = ALL;
  for (const region of SHADED_OF[cell]) {
    let placed = 0;
    let empty = 0;
    for (const other of region) {
      if (s.val[other]) placed |= 1 << (s.val[other] - 1);
      else empty++;
    }
    const distinct = POP[placed];
    if (distinct > 4) return 0;
    if (distinct === 4) mask &= placed;
    else if (distinct + empty === 4) mask &= ~placed;
  }
  return mask;
}

function constraintPass(s) {
  const flags = s.model.flags;
  if (flags.antiDiag && !antiProp(s, flags.antiDiag)) return false;
  for (let i = 0; i < 81; i++) {
    let mask = ALL;
    if (flags.king) mask &= neighborMask(s, i, KING[i], false);
    if (flags.knight) mask &= neighborMask(s, i, KNIGHT[i], false);
    if (flags.nonconsec) mask &= neighborMask(s, i, ORTH[i], true);
    if (flags.entropy) mask &= entropyMask(s, i);
    if (flags.battenburg) mask &= battenburgMask(s, i);
    // The engine applies the placed-digit Anti-Windoku mask to givens, including the
    // branch that clears every digit already present. During search that same branch
    // would erase a digit the solver itself just placed, so empty cells use the mask
    // and filled search cells are checked only when the grid is complete.
    if (flags.antiwindoku && !s.val[i]) mask &= antiWindokuMask(s, i);
    if (mask !== ALL && !narrow(s, i, mask)) return false;
  }
  return true;
}

function hiddenSingles(s) {
  for (const house of s.model.houses) {
    let once = 0;
    let twice = 0;
    let done = 0;
    for (const cell of house) {
      const m = s.cand[cell];
      if (s.val[cell]) done |= m;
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
      for (const cell of house) {
        if (!s.val[cell] && s.cand[cell] & low) {
          if (!assignCell(s, cell, low)) return false;
          break;
        }
      }
    }
  }
  return true;
}

function givensPassEngineMasks(s) {
  if (!s.model.flags.antiwindoku) return true;
  for (let i = 0; i < 81; i++) {
    if (!s.val[i]) continue;
    if ((antiWindokuMask(s, i) & (1 << (s.val[i] - 1))) === 0) return false;
  }
  return true;
}

function completeAntiWindoku(s) {
  if (!s.model.flags.antiwindoku) return true;
  for (const region of WINDOKU_WINDOWS) {
    let placed = 0;
    for (const cell of region) placed |= 1 << (s.val[cell] - 1);
    if (POP[placed] !== 4) return false;
  }
  return true;
}

function propagate(s) {
  for (;;) {
    const beforeSolved = s.solved;
    const before = s.cand.slice();
    if (!constraintPass(s)) return false;
    if (!hiddenSingles(s)) return false;
    if (s.solved === beforeSolved && equalCand(before, s.cand)) return true;
  }
}

function equalCand(a, b) {
  for (let i = 0; i < 81; i++) if (a[i] !== b[i]) return false;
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

function initState(s, puzzle) {
  s.clear();
  for (let i = 0; i < 81; i++) {
    if (puzzle[i] && !assignCell(s, i, 1 << (puzzle[i] - 1))) return false;
  }
  return givensPassEngineMasks(s);
}

function countRec(s, limit, bag) {
  const mark = s.mark();
  if (!propagate(s)) {
    s.undo(mark);
    return 0;
  }
  if (s.solved === 81) {
    const ok = completeAntiWindoku(s);
    if (ok && bag) bag.push(s.val.slice());
    s.undo(mark);
    return ok ? 1 : 0;
  }
  const best = chooseCell(s);
  let m = s.cand[best];
  let cnt = 0;
  while (m) {
    const bit = m & -m;
    m &= m - 1;
    const branch = s.mark();
    if (assignCell(s, best, bit)) {
      cnt += countRec(s, limit - cnt, bag);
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

function findRec(s, out) {
  if (!propagate(s)) return false;
  if (s.solved === 81) {
    if (!completeAntiWindoku(s)) return false;
    out.set(s.val);
    return true;
  }
  const best = chooseCell(s);
  let m = s.cand[best];
  while (m) {
    const bit = m & -m;
    m &= m - 1;
    const branch = s.mark();
    if (assignCell(s, best, bit) && findRec(s, out)) {
      s.undo(branch);
      return true;
    }
    s.undo(branch);
  }
  return false;
}

function countKind(kind, puzzle, limit, bag) {
  const state = new State(getModel(kind));
  if (!initState(state, puzzle)) return 0;
  return countRec(state, limit, bag);
}

function findKind(kind, puzzle, out) {
  const state = new State(getModel(kind));
  if (!initState(state, puzzle)) return false;
  return findRec(state, out);
}

function sameGrid(a, b) {
  for (let i = 0; i < 81; i++) if (a[i] !== b[i]) return false;
  return true;
}

function countOneOfEach(puzzle, limit) {
  const first = countKind("one-main", puzzle, limit);
  if (first >= limit) return first;
  return first + countKind("one-anti", puzzle, limit - first);
}

function countEither(puzzle, limit) {
  const found = [];
  countKind("anti-king", puzzle, limit + 1, found);
  if (found.length < limit) countKind("anti-knight", puzzle, limit + 1, found);
  const unique = [];
  for (const grid of found) {
    if (!unique.some((item) => sameGrid(item, grid))) unique.push(grid);
    if (unique.length >= limit) break;
  }
  return unique.length;
}

function findOneOfEach(puzzle, out) {
  if (findKind("one-main", puzzle, out)) return true;
  return findKind("one-anti", puzzle, out);
}

function findEither(puzzle, out) {
  if (findKind("anti-king", puzzle, out)) return true;
  return findKind("anti-knight", puzzle, out);
}

function classicOk(grid) {
  for (const unit of CLASSIC) {
    let seen = 0;
    for (const cell of unit) {
      const digit = grid[cell];
      if (digit < 1 || digit > 9) return false;
      const bit = 1 << (digit - 1);
      if (seen & bit) return false;
      seen |= bit;
    }
  }
  return true;
}

function distinctOk(grid, groups, need) {
  for (const group of groups) {
    const seen = new Set();
    for (const cell of group) seen.add(grid[cell]);
    if (seen.size !== need) return false;
  }
  return true;
}

function antiDiagOk(grid, diagonal) {
  const masks = [0, 0, 0];
  for (let t = 0; t < 3; t++) {
    for (let k = 0; k < 3; k++) masks[t] |= 1 << (grid[diagonal[3 * t + k]] - 1);
  }
  return masks[0] === masks[1] && masks[1] === masks[2] && POP[masks[0]] === 3;
}

function uniqueDiagOk(grid, diagonal) {
  let seen = 0;
  for (const cell of diagonal) {
    const bit = 1 << (grid[cell] - 1);
    if (seen & bit) return false;
    seen |= bit;
  }
  return POP[seen] === 9;
}

function kingOk(grid) {
  for (let i = 0; i < 81; i++) {
    for (const other of KING[i]) if (grid[other] === grid[i]) return false;
  }
  return true;
}

function knightOk(grid) {
  for (let i = 0; i < 81; i++) {
    for (const other of KNIGHT[i]) if (grid[other] === grid[i]) return false;
  }
  return true;
}

function nonconsecOk(grid) {
  for (let i = 0; i < 81; i++) {
    for (const other of ORTH[i]) if (Math.abs(grid[other] - grid[i]) === 1) return false;
  }
  return true;
}

function entropyOk(grid) {
  for (const window of WINDOWS_2X2) {
    let bands = 0;
    for (const cell of window) bands |= BAND[((grid[cell] - 1) / 3) | 0];
    if (bands !== 0x1ff) return false;
  }
  return true;
}

function battenburgOk(grid) {
  for (const window of WINDOWS_2X2) {
    const firstOdd = grid[window[0]] % 2 === grid[window[3]] % 2 && grid[window[0]] % 2 === 1;
    const firstEven = grid[window[0]] % 2 === grid[window[3]] % 2 && grid[window[0]] % 2 === 0;
    const secondOdd = grid[window[1]] % 2 === grid[window[2]] % 2 && grid[window[1]] % 2 === 1;
    const secondEven = grid[window[1]] % 2 === grid[window[2]] % 2 && grid[window[1]] % 2 === 0;
    if ((firstOdd && secondEven) || (firstEven && secondOdd)) return false;
  }
  return true;
}

function antiWindokuOk(grid) {
  for (const region of WINDOKU_WINDOWS) {
    const seen = new Set();
    for (const cell of region) seen.add(grid[cell]);
    if (seen.size !== 4) return false;
  }
  return true;
}

export function extraFits(variant, puzzle, solution) {
  if (!classicOk(solution)) return false;
  if (variant === "one-of-each") {
    const mainUnique = uniqueDiagOk(solution, DIAG) && antiDiagOk(solution, ANTI);
    const antiUnique = uniqueDiagOk(solution, ANTI) && antiDiagOk(solution, DIAG);
    if (!mainUnique && !antiUnique) return false;
  } else if (variant === "double-diagonal" && !distinctOk(solution, DOUBLE_DIAGONAL, 8)) return false;
  else if (variant === "hashtag" && !distinctOk(solution, HASHTAG, 9)) return false;
  else if (variant === "windoku" && !distinctOk(solution, WINDOKU_HOUSES, 9)) return false;
  else if (variant === "disjoint-groups" && !distinctOk(solution, DISJOINT, 9)) return false;
  else if (variant === "anti-king" && !kingOk(solution)) return false;
  else if (variant === "anti-knight" && !knightOk(solution)) return false;
  else if (variant === "anti-king-and-anti-knight" && !(kingOk(solution) && knightOk(solution))) return false;
  else if (variant === "anti-knight-or-anti-king" && !(kingOk(solution) || knightOk(solution))) return false;
  else if (variant === "entropy" && !entropyOk(solution)) return false;
  else if (variant === "anti-battenburg" && !battenburgOk(solution)) return false;
  else if (variant === "anti-windoku" && !antiWindokuOk(solution)) return false;
  else if (variant === "non-consecutive" && !nonconsecOk(solution)) return false;
  for (let i = 0; i < 81; i++) {
    if (puzzle[i] && puzzle[i] !== solution[i]) return false;
  }
  return true;
}

function clueCount(puzzle) {
  let n = 0;
  for (let i = 0; i < 81; i++) if (puzzle[i]) n++;
  return n;
}

export function solveExtra(variant, puzzle) {
  const solution = new Uint8Array(81);
  let found = false;
  if (variant === "one-of-each") found = findOneOfEach(puzzle, solution);
  else if (variant === "anti-knight-or-anti-king") found = findEither(puzzle, solution);
  else found = findKind(variant, puzzle, solution);
  if (!found || !extraFits(variant, puzzle, solution)) return null;
  return solution;
}

export function verifyExtra(variant, puzzle) {
  const clues = clueCount(puzzle);
  let solutions = 0;
  if (variant === "one-of-each") solutions = countOneOfEach(puzzle, 2);
  else if (variant === "anti-knight-or-anti-king") solutions = countEither(puzzle, 2);
  else solutions = countKind(variant, puzzle, 2);
  let solution = null;
  if (solutions === 1) {
    solution = new Uint8Array(81);
    let found = false;
    if (variant === "one-of-each") found = findOneOfEach(puzzle, solution);
    else if (variant === "anti-knight-or-anti-king") found = findEither(puzzle, solution);
    else found = findKind(variant, puzzle, solution);
    if (!found || !extraFits(variant, puzzle, solution)) {
      return { clues, solutions: 0, unique: false, complete: true, solution: null, ok: false };
    }
  }
  return {
    clues,
    solutions,
    unique: solutions === 1,
    complete: true,
    solution,
    ok: solutions === 1 && solution !== null,
  };
}
