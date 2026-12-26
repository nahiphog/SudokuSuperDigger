// Extended Sudoku Version 2: 12x12 board, 108 active cells, four black 3x3 boxes.

export const EXTENDED_SIZE = 144;

export function isExtendedBlack(index) {
  const row = Math.floor(index / 12);
  const col = index % 12;
  const br = Math.floor(row / 3);
  const bc = Math.floor(col / 3);
  return (br === 0 && bc === 3) || (br === 1 && bc === 1) || (br === 2 && bc === 2) || (br === 3 && bc === 0);
}

const UNITS = [];
const ACTIVE = [];
for (let i = 0; i < 144; i++) if (!isExtendedBlack(i)) ACTIVE.push(i);

for (let r = 0; r < 12; r++) {
  const row = [];
  for (let c = 0; c < 12; c++) if (!isExtendedBlack(r * 12 + c)) row.push(r * 12 + c);
  UNITS.push(row);
}
for (let c = 0; c < 12; c++) {
  const col = [];
  for (let r = 0; r < 12; r++) if (!isExtendedBlack(r * 12 + c)) col.push(r * 12 + c);
  UNITS.push(col);
}
for (let br = 0; br < 4; br++) {
  for (let bc = 0; bc < 4; bc++) {
    if (isExtendedBlack(br * 3 * 12 + bc * 3)) continue;
    const box = [];
    for (let r = 0; r < 3; r++) for (let c = 0; c < 3; c++) box.push((br * 3 + r) * 12 + bc * 3 + c);
    UNITS.push(box);
  }
}

const PEERS = Array.from({ length: 144 }, () => []);
for (const unit of UNITS) {
  for (const cell of unit) {
    for (const other of unit) {
      if (other !== cell && !PEERS[cell].includes(other)) PEERS[cell].push(other);
    }
  }
}

export function extendedClueCount(puzzle) {
  let n = 0;
  for (const cell of ACTIVE) if (puzzle[cell]) n++;
  return n;
}

export function extendedPuzzleToString(puzzle) {
  let text = "";
  for (let i = 0; i < 144; i++) text += !isExtendedBlack(i) && puzzle[i] ? String(puzzle[i]) : ".";
  return text;
}

export function extendedStringToPuzzle(text) {
  const raw = String(text || "").replace(/\s+/g, "");
  if (raw.length !== 144) throw new Error("Extended puzzle must be 144 characters");
  const puzzle = new Uint8Array(144);
  for (let i = 0; i < 144; i++) {
    const ch = raw[i];
    if (isExtendedBlack(i)) {
      if (ch !== "." && ch !== "0") throw new Error("Extended black cells must be empty");
      continue;
    }
    if (ch === "." || ch === "0") puzzle[i] = 0;
    else if (ch >= "1" && ch <= "9") puzzle[i] = ch.charCodeAt(0) - 48;
    else throw new Error("Invalid Extended character");
  }
  return puzzle;
}

function popcnt(mask) {
  let n = 0;
  let x = mask;
  while (x) {
    n++;
    x &= x - 1;
  }
  return n;
}

function propagate(cand, val) {
  let changed = true;
  while (changed) {
    changed = false;
    for (const cell of ACTIVE) {
      if (val[cell]) continue;
      if (!cand[cell]) return false;
      if (popcnt(cand[cell]) === 1) {
        val[cell] = 32 - Math.clz32(cand[cell]);
        const bit = cand[cell];
        for (const peer of PEERS[cell]) {
          if (val[peer] === val[cell]) return false;
          if (!val[peer] && cand[peer] & bit) {
            cand[peer] &= ~bit;
            if (!cand[peer]) return false;
            changed = true;
          }
        }
        changed = true;
      }
    }
    for (const unit of UNITS) {
      for (let digit = 1; digit <= 9; digit++) {
        const bit = 1 << (digit - 1);
        let place = -1;
        let count = 0;
        let present = false;
        for (const cell of unit) {
          if (val[cell] === digit) {
            present = true;
            break;
          }
          if (!val[cell] && cand[cell] & bit) {
            count++;
            place = cell;
          }
        }
        if (present) continue;
        if (!count) return false;
        if (count === 1 && !val[place]) {
          val[place] = digit;
          cand[place] = bit;
          changed = true;
        }
      }
    }
  }
  return true;
}

function search(cand, val, limit, found) {
  if (!propagate(cand, val)) return;
  let best = -1;
  let bestCount = 10;
  for (const cell of ACTIVE) {
    if (val[cell]) continue;
    const count = popcnt(cand[cell]);
    if (count < bestCount) {
      best = cell;
      bestCount = count;
      if (count === 2) break;
    }
  }
  if (best < 0) {
    found.push(val.slice());
    return;
  }
  for (let digit = 1; digit <= 9 && found.length < limit; digit++) {
    if ((cand[best] & (1 << (digit - 1))) === 0) continue;
    const nextCand = cand.slice();
    const nextVal = val.slice();
    nextVal[best] = digit;
    nextCand[best] = 1 << (digit - 1);
    let ok = true;
    for (const peer of PEERS[best]) {
      if (nextVal[peer] === digit) {
        ok = false;
        break;
      }
      nextCand[peer] &= ~(1 << (digit - 1));
      if (!nextVal[peer] && !nextCand[peer]) {
        ok = false;
        break;
      }
    }
    if (ok) search(nextCand, nextVal, limit, found);
  }
}

function startState(puzzle) {
  const cand = new Uint16Array(144);
  const val = new Uint8Array(144);
  for (const cell of ACTIVE) cand[cell] = 0x1ff;
  for (const cell of ACTIVE) {
    if (!puzzle[cell]) continue;
    if (val[cell] && val[cell] !== puzzle[cell]) return null;
    val[cell] = puzzle[cell];
    cand[cell] = 1 << (puzzle[cell] - 1);
    for (const peer of PEERS[cell]) {
      if (val[peer] === puzzle[cell]) return null;
      cand[peer] &= ~(1 << (puzzle[cell] - 1));
      if (!val[peer] && !cand[peer]) return null;
    }
  }
  return { cand, val };
}

export function solveExtended(puzzle) {
  const state = startState(puzzle);
  if (!state) return null;
  const found = [];
  search(state.cand, state.val, 1, found);
  return found[0] || null;
}

export function verifyExtended(puzzle) {
  const clues = extendedClueCount(puzzle);
  const state = startState(puzzle);
  if (!state) return { clues, solutions: 0, unique: false, complete: true, solution: null, ok: false };
  const found = [];
  search(state.cand, state.val, 2, found);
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

export function extendedSolutionFits(puzzle, solution) {
  for (const unit of UNITS) {
    let seen = 0;
    for (const cell of unit) {
      const digit = solution[cell];
      if (digit < 1 || digit > 9) return false;
      const bit = 1 << (digit - 1);
      if (seen & bit) return false;
      seen |= bit;
    }
  }
  for (let i = 0; i < 144; i++) {
    if (isExtendedBlack(i)) {
      if (solution[i]) return false;
      continue;
    }
    if (puzzle[i] && puzzle[i] !== solution[i]) return false;
  }
  return true;
}
