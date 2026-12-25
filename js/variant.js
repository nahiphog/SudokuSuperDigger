// Uniqueness checks for diagonal and anti-diagonal Sudoku.
// A count is complete: there is no node budget that could hide a second solution.

import { extraFits, isExtraVariant, solveExtra, verifyExtra } from "./extra-variants.js";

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

const DIAG = [0, 10, 20, 30, 40, 50, 60, 70, 80];
const ANTI = [8, 16, 24, 32, 40, 48, 56, 64, 72];

function peersFor(diagonal) {
  const peers = [];
  const counts = new Uint8Array(81);
  for (let i = 0; i < 81; i++) {
    const r = (i / 9) | 0;
    const c = i % 9;
    const b = ((r / 3) | 0) * 3 + ((c / 3) | 0);
    const list = [];
    for (let j = 0; j < 81; j++) {
      if (j === i) continue;
      const r2 = (j / 9) | 0;
      const c2 = j % 9;
      const b2 = ((r2 / 3) | 0) * 3 + ((c2 / 3) | 0);
      const sameDiag = diagonal && ((r === c && r2 === c2) || (r + c === 8 && r2 + c2 === 8));
      if (r === r2 || c === c2 || b === b2 || sameDiag) list.push(j);
    }
    peers.push(list);
    counts[i] = list.length;
  }
  return peers;
}

const DIAG_PEERS = peersFor(true);
const ANTI_PEERS = peersFor(false);

// Queen seeing rule. Change queenSees() if the constraint is clarified.
// Current reading: two cells see each other when they share any diagonal line,
// that is |r1-r2| == |c1-c2| for distinct cells. Only the digit 9 is constrained.
const QUEEN_DIGIT = 9;

function queenSees(a, b) {
  if (a === b) return false;
  const r1 = (a / 9) | 0;
  const c1 = a % 9;
  const r2 = (b / 9) | 0;
  const c2 = b % 9;
  return Math.abs(r1 - r2) === Math.abs(c1 - c2);
}

const QUEEN_PEERS = [];
for (let i = 0; i < 81; i++) {
  const list = [];
  for (let j = 0; j < 81; j++) if (queenSees(i, j)) list.push(j);
  QUEEN_PEERS.push(list);
}

function unitsFor(diagonal) {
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
  if (diagonal) units.push(DIAG.slice(), ANTI.slice());
  return units;
}

const DIAG_UNITS = unitsFor(true);
const ANTI_UNITS = unitsFor(false);

class State {
  constructor(peers) {
    this.peers = peers;
    this.cand = new Uint16Array(81);
    this.val = new Uint8Array(81);
    this.solved = 0;
    this.trailCell = new Int16Array(8192);
    this.trailCand = new Uint16Array(8192);
    this.trailAssign = new Uint8Array(8192);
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
  const q = s.queue;
  let qh = 0;
  let qt = 0;
  q[qt++] = i;
  while (qh < qt) {
    const c = q[qh++];
    const b = s.cand[c];
    const nb = ~b & ALL;
    const peers = s.peers[c];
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
            q[qt++] = p;
          }
        }
      }
    }
  }
  return true;
}

function narrow(s, c, mask) {
  const m = s.cand[c] & mask;
  if (!m) return false;
  if (m === s.cand[c]) return true;
  if ((m & (m - 1)) === 0) return assignCell(s, c, m);
  s.note(c, 0);
  s.cand[c] = m;
  return true;
}

function antiProp(s) {
  for (const D of [DIAG, ANTI]) {
    let placed = 0;
    for (let k = 0; k < 9; k++) if (s.val[D[k]]) placed |= s.cand[D[k]];
    const np = POP[placed];
    if (np > 3) return false;
    if (np === 3) {
      for (let k = 0; k < 9; k++) {
        if (!narrow(s, D[k], placed)) return false;
      }
    }
    for (let bit = 1; bit <= 0x100; bit <<= 1) {
      if ((placed & bit) === 0) continue;
      for (let t = 0; t < 3; t++) {
        let present = 0;
        let where = -1;
        let nw = 0;
        for (let k = 0; k < 3; k++) {
          const c = D[3 * t + k];
          if (s.val[c]) {
            if (s.cand[c] === bit) present = 1;
          } else if (s.cand[c] & bit) {
            nw++;
            where = c;
          }
        }
        if (present) continue;
        if (nw === 0) return false;
        if (nw === 1 && !assignCell(s, where, bit)) return false;
      }
    }
  }
  return true;
}

function queenProp(s) {
  const nine = 1 << (QUEEN_DIGIT - 1);
  for (let i = 0; i < 81; i++) {
    if (s.val[i] !== QUEEN_DIGIT) continue;
    const seen = QUEEN_PEERS[i];
    for (let k = 0; k < seen.length; k++) {
      const j = seen[k];
      if (s.val[j] === QUEEN_DIGIT) return false;
      if (!s.val[j] && s.cand[j] & nine) {
        if (!narrow(s, j, s.cand[j] & ~nine)) return false;
      }
    }
  }
  return true;
}

// Dutch flatmates: every 5 has a 1 directly above it, a 9 directly below it, or both.
// A 5 in the top row needs a 9 below. A 5 in the bottom row needs a 1 above.
function flatCanBe(s, cell, digit) {
  if (cell < 0 || cell > 80) return false;
  if (s.val[cell]) return s.val[cell] === digit;
  return (s.cand[cell] & (1 << (digit - 1))) !== 0;
}

function flatFivePossible(s, i) {
  const above = i >= 9 ? i - 9 : -1;
  const below = i < 72 ? i + 9 : -1;
  return flatCanBe(s, above, 1) || flatCanBe(s, below, 9);
}

function dutchProp(s) {
  const five = 1 << 4;
  const one = 1;
  const nine = 1 << 8;
  for (let i = 0; i < 81; i++) {
    if (s.val[i] || (s.cand[i] & five) === 0) continue;
    if (flatFivePossible(s, i)) continue;
    if (!narrow(s, i, s.cand[i] & ~five)) return false;
  }
  for (let i = 0; i < 81; i++) {
    if (s.val[i] !== 5) continue;
    const above = i >= 9 ? i - 9 : -1;
    const below = i < 72 ? i + 9 : -1;
    const aboveOk = flatCanBe(s, above, 1);
    const belowOk = flatCanBe(s, below, 9);
    if (!aboveOk && !belowOk) return false;
    if (!aboveOk) {
      if (below < 0 || !assignCell(s, below, nine)) return false;
    } else if (!belowOk) {
      if (above < 0 || !assignCell(s, above, one)) return false;
    }
  }
  return true;
}

function poleCanBe(s, cell, digit) {
  if (s.val[cell]) return s.val[cell] === digit;
  return (s.cand[cell] & (1 << (digit - 1))) !== 0;
}

function poleForce(s, cell, digit) {
  const bit = 1 << (digit - 1);
  if (s.val[cell]) return s.val[cell] === digit;
  return assignCell(s, cell, bit);
}

function poleRemove(s, cell, digit) {
  const bit = 1 << (digit - 1);
  if (s.val[cell]) return s.val[cell] !== digit;
  if ((s.cand[cell] & bit) === 0) return true;
  return narrow(s, cell, s.cand[cell] & ~bit);
}

function poleProp(s) {
  for (let r = 0; r < 9; r++) {
    const left = r * 9;
    let ones = 0;
    let oneCol = -1;
    for (let c = 0; c < 9; c++) {
      if (s.val[r * 9 + c] === 1) {
        ones++;
        oneCol = c;
      }
    }
    if (ones > 1) return false;
    if (ones === 1 && !poleForce(s, left, oneCol + 1)) return false;
    if (!s.val[left]) {
      let mask = 0;
      for (let c = 0; c < 9; c++) if (poleCanBe(s, r * 9 + c, 1)) mask |= 1 << c;
      if (!narrow(s, left, mask)) return false;
    }
    if (s.val[left]) {
      const c = s.val[left] - 1;
      if (!poleForce(s, r * 9 + c, 1)) return false;
      for (let c2 = 0; c2 < 9; c2++) if (c2 !== c && !poleRemove(s, r * 9 + c2, 1)) return false;
    }
  }
  for (let c = 0; c < 9; c++) {
    const top = c;
    let ones = 0;
    let oneRow = -1;
    for (let r = 0; r < 9; r++) {
      if (s.val[r * 9 + c] === 1) {
        ones++;
        oneRow = r;
      }
    }
    if (ones > 1) return false;
    if (ones === 1 && !poleForce(s, top, oneRow + 1)) return false;
    if (!s.val[top]) {
      let mask = 0;
      for (let r = 0; r < 9; r++) if (poleCanBe(s, r * 9 + c, 1)) mask |= 1 << r;
      if (!narrow(s, top, mask)) return false;
    }
    if (s.val[top]) {
      const r = s.val[top] - 1;
      if (!poleForce(s, r * 9 + c, 1)) return false;
      for (let r2 = 0; r2 < 9; r2++) if (r2 !== r && !poleRemove(s, r2 * 9 + c, 1)) return false;
    }
  }
  return true;
}

function sumsProp(s) {
  if (s.val[40]) {
    if (s.val[40] !== 5) return false;
  } else if (!assignCell(s, 40, 1 << 4)) {
    return false;
  }
  for (let i = 0; i < 40; i++) {
    const j = 80 - i;
    if (s.val[i] && !poleForce(s, j, 10 - s.val[i])) return false;
    if (s.val[j] && !poleForce(s, i, 10 - s.val[j])) return false;
    if (!s.val[i]) {
      let mask = 0;
      for (let d = 1; d <= 9; d++) if (poleCanBe(s, j, 10 - d)) mask |= 1 << (d - 1);
      if (!narrow(s, i, mask)) return false;
    }
    if (!s.val[j]) {
      let mask = 0;
      for (let d = 1; d <= 9; d++) if (poleCanBe(s, i, 10 - d)) mask |= 1 << (d - 1);
      if (!narrow(s, j, mask)) return false;
    }
  }
  return true;
}

const ORTH = [];
for (let i = 0; i < 81; i++) {
  const r = (i / 9) | 0;
  const c = i % 9;
  const list = [];
  if (r > 0) list.push(i - 9);
  if (r < 8) list.push(i + 9);
  if (c > 0) list.push(i - 1);
  if (c < 8) list.push(i + 1);
  ORTH.push(list);
}

const ODD_MASK = 0x155;
const EVEN_MASK = 0x0aa;

function touchyCanBe(s, cell, digit) {
  if (digit < 1 || digit > 9) return false;
  if (s.val[cell]) return s.val[cell] === digit;
  return (s.cand[cell] & (1 << (digit - 1))) !== 0;
}

function touchySupported(s, cell, digit) {
  for (const n of ORTH[cell]) {
    if (touchyCanBe(s, n, digit - 1) || touchyCanBe(s, n, digit + 1)) return true;
  }
  return false;
}

function touchyConsecMask(digit) {
  let mask = 0;
  if (digit > 1) mask |= 1 << (digit - 2);
  if (digit < 9) mask |= 1 << digit;
  return mask;
}

function touchyProp(s) {
  for (let i = 0; i < 81; i++) {
    let keep = 0;
    for (let d = 1; d <= 9; d++) {
      if ((s.cand[i] & (1 << (d - 1))) && touchySupported(s, i, d)) keep |= 1 << (d - 1);
    }
    if (!keep) return false;
    if (keep !== s.cand[i] && !narrow(s, i, keep)) return false;
    if (!s.val[i]) continue;
    const digit = s.val[i];
    let supporters = 0;
    let last = -1;
    for (const n of ORTH[i]) {
      if (touchyCanBe(s, n, digit - 1) || touchyCanBe(s, n, digit + 1)) {
        supporters++;
        last = n;
      }
    }
    if (supporters === 0) return false;
    if (supporters === 1 && !narrow(s, last, touchyConsecMask(digit))) return false;
  }
  return true;
}

function quadroProp(s) {
  for (let r = 0; r < 8; r++) {
    for (let c = 0; c < 8; c++) {
      const cells = [r * 9 + c, r * 9 + c + 1, (r + 1) * 9 + c, (r + 1) * 9 + c + 1];
      let onlyOdd = 0;
      let onlyEven = 0;
      for (const cell of cells) {
        if ((s.cand[cell] & EVEN_MASK) === 0) onlyOdd++;
        if ((s.cand[cell] & ODD_MASK) === 0) onlyEven++;
      }
      if (onlyOdd === 4 || onlyEven === 4) return false;
      if (onlyOdd === 3) {
        for (const cell of cells) {
          if ((s.cand[cell] & EVEN_MASK) !== 0 && !narrow(s, cell, EVEN_MASK)) return false;
        }
      }
      if (onlyEven === 3) {
        for (const cell of cells) {
          if ((s.cand[cell] & ODD_MASK) !== 0 && !narrow(s, cell, ODD_MASK)) return false;
        }
      }
    }
  }
  return true;
}

function propagate(s, units, anti, queen, dutch, pole, sums, touchy, quadro) {
  for (;;) {
    const beforeSolved = s.solved;
    const before = s.cand.slice();
    if (anti && !antiProp(s)) return false;
    if (queen && !queenProp(s)) return false;
    if (dutch && !dutchProp(s)) return false;
    if (pole && !poleProp(s)) return false;
    if (sums && !sumsProp(s)) return false;
    if (touchy && !touchyProp(s)) return false;
    if (quadro && !quadroProp(s)) return false;
    let changed = 0;
    for (const unit of units) {
      let once = 0;
      let twice = 0;
      let done = 0;
      for (const c of unit) {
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
        for (const c of unit) {
          if (!s.val[c] && s.cand[c] & low) {
            if (!assignCell(s, c, low)) return false;
            changed = 1;
            break;
          }
        }
      }
    }
    if (anti || queen || dutch || pole || sums || touchy || quadro) {
      if (s.solved === beforeSolved && equalCand(before, s.cand)) return true;
    } else if (!changed || s.solved === 81) {
      return true;
    }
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

function countRec(s, units, anti, queen, dutch, pole, sums, touchy, quadro, limit) {
  const mark = s.mark();
  if (!propagate(s, units, anti, queen, dutch, pole, sums, touchy, quadro)) {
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
      cnt += countRec(s, units, anti, queen, dutch, pole, sums, touchy, quadro, limit - cnt);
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

function initState(s, puzzle) {
  s.clear();
  for (let i = 0; i < 81; i++) {
    if (puzzle[i] && !assignCell(s, i, 1 << (puzzle[i] - 1))) return false;
  }
  return true;
}

function findOne(s, units, anti, queen, dutch, pole, sums, touchy, quadro, out) {
  if (!propagate(s, units, anti, queen, dutch, pole, sums, touchy, quadro)) return false;
  if (s.solved === 81) {
    out.set(s.val);
    return true;
  }
  const best = chooseCell(s);
  let m = s.cand[best];
  while (m) {
    const bit = m & -m;
    m &= m - 1;
    const branch = s.mark();
    if (assignCell(s, best, bit) && findOne(s, units, anti, queen, dutch, pole, sums, touchy, quadro, out)) {
      s.undo(branch);
      return true;
    }
    s.undo(branch);
  }
  return false;
}

export function clueCount(puzzle) {
  let n = 0;
  for (let i = 0; i < 81; i++) if (puzzle[i]) n++;
  return n;
}

export function puzzleToString(puzzle) {
  let s = "";
  for (let i = 0; i < 81; i++) s += puzzle[i] ? String(puzzle[i]) : ".";
  return s;
}

export function stringToPuzzle(text) {
  if (typeof text !== "string" || text.length !== 81) throw new Error("Puzzle string must be 81 characters");
  const puzzle = new Uint8Array(81);
  for (let i = 0; i < 81; i++) {
    const ch = text[i];
    if (ch === "." || ch === "0") puzzle[i] = 0;
    else if (ch >= "1" && ch <= "9") puzzle[i] = ch.charCodeAt(0) - 48;
    else throw new Error("Invalid puzzle character");
  }
  return puzzle;
}

function diagonalOk(grid) {
  for (const D of [DIAG, ANTI]) {
    let seen = 0;
    for (const c of D) {
      const bit = 1 << (grid[c] - 1);
      if (seen & bit) return false;
      seen |= bit;
    }
    if (POP[seen] !== 9) return false;
  }
  return true;
}

function sumsOk(grid) {
  if (grid[40] !== 5) return false;
  for (let i = 0; i < 81; i++) {
    if (grid[i] + grid[80 - i] !== 10) return false;
  }
  return true;
}

function poleOk(grid) {
  for (let r = 0; r < 9; r++) {
    const want = grid[r * 9];
    if (want < 1 || want > 9 || grid[r * 9 + (want - 1)] !== 1) return false;
    for (let c = 0; c < 9; c++) {
      if (grid[r * 9 + c] === 1 && c !== want - 1) return false;
    }
  }
  for (let c = 0; c < 9; c++) {
    const want = grid[c];
    if (want < 1 || want > 9 || grid[(want - 1) * 9 + c] !== 1) return false;
    for (let r = 0; r < 9; r++) {
      if (grid[r * 9 + c] === 1 && r !== want - 1) return false;
    }
  }
  return true;
}

function touchyOk(grid) {
  for (let i = 0; i < 81; i++) {
    let ok = false;
    for (const n of ORTH[i]) {
      if (Math.abs(grid[n] - grid[i]) === 1) ok = true;
    }
    if (!ok) return false;
  }
  return true;
}

function quadroOk(grid) {
  for (let r = 0; r < 8; r++) {
    for (let c = 0; c < 8; c++) {
      const odds =
        (grid[r * 9 + c] & 1) +
        (grid[r * 9 + c + 1] & 1) +
        (grid[(r + 1) * 9 + c] & 1) +
        (grid[(r + 1) * 9 + c + 1] & 1);
      if (odds === 0 || odds === 4) return false;
    }
  }
  return true;
}

function dutchOk(grid) {
  for (let i = 0; i < 81; i++) {
    if (grid[i] !== 5) continue;
    const r = (i / 9) | 0;
    const above = r > 0 && grid[i - 9] === 1;
    const below = r < 8 && grid[i + 9] === 9;
    if (!above && !below) return false;
  }
  return true;
}

function queenOk(grid) {
  const spots = [];
  for (let i = 0; i < 81; i++) if (grid[i] === QUEEN_DIGIT) spots.push(i);
  for (let a = 0; a < spots.length; a++) {
    for (let b = a + 1; b < spots.length; b++) {
      if (queenSees(spots[a], spots[b])) return false;
    }
  }
  return spots.length === 9;
}

function antiOk(grid) {
  for (const D of [DIAG, ANTI]) {
    const masks = [0, 0, 0];
    for (let t = 0; t < 3; t++) {
      for (let k = 0; k < 3; k++) masks[t] |= 1 << (grid[D[3 * t + k]] - 1);
    }
    if (masks[0] !== masks[1] || masks[1] !== masks[2]) return false;
    if (POP[masks[0]] !== 3) return false;
  }
  return true;
}

function classicOk(grid) {
  const units = unitsFor(false);
  for (const unit of units) {
    let seen = 0;
    for (const c of unit) {
      const d = grid[c];
      if (d < 1 || d > 9) return false;
      const bit = 1 << (d - 1);
      if (seen & bit) return false;
      seen |= bit;
    }
  }
  return true;
}

export function solutionFits(variant, puzzle, solution) {
  if (!classicOk(solution)) return false;
  if (variant === "diagonal" && !diagonalOk(solution)) return false;
  if (variant === "anti" && !antiOk(solution)) return false;
  if (variant === "queen" && !queenOk(solution)) return false;
  if (variant === "dutch" && !dutchOk(solution)) return false;
  if (variant === "pole" && !poleOk(solution)) return false;
  if (variant === "sums" && !sumsOk(solution)) return false;
  if (variant === "touchy" && !touchyOk(solution)) return false;
  if (variant === "quadro" && !quadroOk(solution)) return false;
  if (isExtraVariant(variant)) return extraFits(variant, puzzle, solution);
  for (let i = 0; i < 81; i++) {
    if (puzzle[i] && puzzle[i] !== solution[i]) return false;
  }
  return true;
}

export function solveVariant(variant, puzzle) {
  if (isExtraVariant(variant)) return solveExtra(variant, puzzle);
  const diagonal = variant === "diagonal";
  const anti = variant === "anti";
  const queen = variant === "queen";
  const dutch = variant === "dutch";
  const pole = variant === "pole";
  const sums = variant === "sums";
  const touchy = variant === "touchy";
  const quadro = variant === "quadro";
  const units = diagonal ? DIAG_UNITS : ANTI_UNITS;
  const state = new State(diagonal ? DIAG_PEERS : ANTI_PEERS);
  if (!initState(state, puzzle)) return null;
  const solution = new Uint8Array(81);
  if (!findOne(state, units, anti, queen, dutch, pole, sums, touchy, quadro, solution)) return null;
  if (!solutionFits(variant, puzzle, solution)) return null;
  return solution;
}

export function verifyVariant(variant, puzzle) {
  if (isExtraVariant(variant)) return verifyExtra(variant, puzzle);
  const diagonal = variant === "diagonal";
  const anti = variant === "anti";
  const queen = variant === "queen";
  const dutch = variant === "dutch";
  const pole = variant === "pole";
  const sums = variant === "sums";
  const touchy = variant === "touchy";
  const quadro = variant === "quadro";
  const peers = diagonal ? DIAG_PEERS : ANTI_PEERS;
  const units = diagonal ? DIAG_UNITS : ANTI_UNITS;
  const state = new State(peers);
  const clues = clueCount(puzzle);
  if (!initState(state, puzzle)) {
    return { clues, solutions: 0, unique: false, complete: true, solution: null, ok: false };
  }
  const solutions = countRec(state, units, anti, queen, dutch, pole, sums, touchy, quadro, 2);
  let solution = null;
  if (solutions === 1) {
    solution = new Uint8Array(81);
    state.clear();
    initState(state, puzzle);
    if (!findOne(state, units, anti, queen, dutch, pole, sums, touchy, quadro, solution) || !solutionFits(variant, puzzle, solution)) {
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
