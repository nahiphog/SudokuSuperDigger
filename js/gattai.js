// Gattai Sudoku: two overlapping 9x9 grids on a 12x12 frame.
// Index = row * 12 + column. Inactive corners stay empty.

export const GATTAI_SIZE = 144;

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

function buildUnits() {
  const units = [];
  for (const [rowOffset, columnOffset] of [
    [0, 0],
    [3, 3],
  ]) {
    for (let n = 0; n < 9; n++) {
      units.push(Array.from({ length: 9 }, (_, column) => (rowOffset + n) * 12 + columnOffset + column));
      units.push(Array.from({ length: 9 }, (_, row) => (rowOffset + row) * 12 + columnOffset + n));
    }
    for (let boxRow = 0; boxRow < 3; boxRow++) {
      for (let boxColumn = 0; boxColumn < 3; boxColumn++) {
        units.push(
          Array.from(
            { length: 9 },
            (_, cell) =>
              (rowOffset + boxRow * 3 + Math.floor(cell / 3)) * 12 + columnOffset + boxColumn * 3 + (cell % 3)
          )
        );
      }
    }
  }
  const seen = new Set();
  const distinct = [];
  for (const unit of units) {
    const key = unit.join(",");
    if (seen.has(key)) continue;
    seen.add(key);
    distinct.push(unit);
  }
  return distinct;
}

export const GATTAI_UNITS = buildUnits();
export const GATTAI_ACTIVE = [...new Set(GATTAI_UNITS.flat())].sort((a, b) => a - b);

const ACTIVE_SET = new Set(GATTAI_ACTIVE);
const PEERS = Array.from({ length: 144 }, () => []);
const HOUSES_OF = Array.from({ length: 144 }, () => []);
for (const unit of GATTAI_UNITS) {
  for (const cell of unit) {
    HOUSES_OF[cell].push(unit);
    for (const other of unit) {
      if (other !== cell && !PEERS[cell].includes(other)) PEERS[cell].push(other);
    }
  }
}

export function isGattaiActive(index) {
  return ACTIVE_SET.has(index);
}

export function isGattaiOverlap(index) {
  const row = (index / 12) | 0;
  const column = index % 12;
  return row >= 3 && row <= 8 && column >= 3 && column <= 8;
}

export function gattaiClueCount(puzzle) {
  let n = 0;
  for (const index of GATTAI_ACTIVE) if (puzzle[index]) n++;
  return n;
}

export function gattaiClueSplit(puzzle) {
  let g1 = 0;
  let overlap = 0;
  let g2 = 0;
  for (const index of GATTAI_ACTIVE) {
    if (!puzzle[index]) continue;
    const row = (index / 12) | 0;
    const column = index % 12;
    const inG1 = row < 9 && column < 9;
    const inG2 = row >= 3 && column >= 3;
    if (inG1 && inG2) overlap++;
    else if (inG1) g1++;
    else g2++;
  }
  return { g1, overlap, g2 };
}

export function gattaiPuzzleToString(puzzle) {
  let text = "";
  for (let i = 0; i < 144; i++) text += puzzle[i] ? String(puzzle[i]) : ".";
  return text;
}

export function gattaiStringToPuzzle(text) {
  if (typeof text !== "string" || text.length !== 144) throw new Error("Gattai string must be 144 characters");
  const puzzle = new Uint8Array(144);
  for (let i = 0; i < 144; i++) {
    const ch = text[i];
    if (!ACTIVE_SET.has(i)) {
      if (ch !== "." && ch !== "0") throw new Error("Inactive Gattai cells must be empty");
      continue;
    }
    if (ch === "." || ch === "0") puzzle[i] = 0;
    else if (ch >= "1" && ch <= "9") puzzle[i] = ch.charCodeAt(0) - 48;
    else throw new Error("Invalid Gattai character");
  }
  return puzzle;
}

function candidates(values, index) {
  let mask = ALL;
  for (const peer of PEERS[index]) {
    if (values[peer]) mask &= ~(1 << (values[peer] - 1));
  }
  return mask;
}

function propagate(values, cand) {
  let changed = true;
  while (changed) {
    changed = false;
    for (const index of GATTAI_ACTIVE) {
      if (values[index]) continue;
      const mask = cand[index] & candidates(values, index);
      if (!mask) return false;
      if (mask !== cand[index]) {
        cand[index] = mask;
        changed = true;
      }
      if (POP[mask] === 1) {
        values[index] = CTZ[mask] + 1;
        cand[index] = mask;
        changed = true;
      }
    }
    for (const unit of GATTAI_UNITS) {
      for (let digit = 1; digit <= 9; digit++) {
        const bit = 1 << (digit - 1);
        let place = -1;
        let count = 0;
        let present = false;
        for (const cell of unit) {
          if (values[cell] === digit) {
            present = true;
            break;
          }
          if (!values[cell] && cand[cell] & bit) {
            count++;
            place = cell;
          }
        }
        if (present) continue;
        if (count === 0) return false;
        if (count === 1 && !values[place]) {
          values[place] = digit;
          cand[place] = bit;
          changed = true;
        }
      }
    }
  }
  return true;
}

function search(values, cand, limit, found) {
  if (!propagate(values, cand)) return 0;
  let best = -1;
  let bestCount = 10;
  for (const index of GATTAI_ACTIVE) {
    if (values[index]) continue;
    const count = POP[cand[index]];
    if (count < bestCount) {
      bestCount = count;
      best = index;
      if (count === 2) break;
    }
  }
  if (best < 0) {
    found.push(values.slice());
    return 1;
  }
  let mask = cand[best];
  let total = 0;
  while (mask) {
    const bit = mask & -mask;
    mask &= mask - 1;
    const nextValues = values.slice();
    const nextCand = cand.slice();
    nextValues[best] = CTZ[bit] + 1;
    nextCand[best] = bit;
    total += search(nextValues, nextCand, limit - total, found);
    if (total >= limit) return total;
  }
  return total;
}

function startState(puzzle) {
  const values = new Uint8Array(144);
  const cand = new Uint16Array(144);
  cand.fill(ALL);
  for (const index of GATTAI_ACTIVE) {
    if (!puzzle[index]) continue;
    for (const peer of PEERS[index]) {
      if (values[peer] === puzzle[index]) return null;
    }
    values[index] = puzzle[index];
    cand[index] = 1 << (puzzle[index] - 1);
  }
  return { values, cand };
}

export function gattaiSolutionFits(puzzle, solution) {
  for (const unit of GATTAI_UNITS) {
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
    if (!ACTIVE_SET.has(i) && solution[i]) return false;
    if (puzzle[i] && puzzle[i] !== solution[i]) return false;
  }
  return true;
}

export function solveGattai(puzzle) {
  const started = startState(puzzle);
  if (!started) return null;
  const found = [];
  search(started.values, started.cand, 1, found);
  const solution = found[0] || null;
  if (!solution || !gattaiSolutionFits(puzzle, solution)) return null;
  return solution;
}

export function verifyGattai(puzzle) {
  const clues = gattaiClueCount(puzzle);
  const started = startState(puzzle);
  if (!started) {
    return { clues, solutions: 0, unique: false, complete: true, solution: null, ok: false };
  }
  const found = [];
  const solutions = search(started.values, started.cand, 2, found);
  const solution = solutions === 1 ? found[0] : null;
  const ok = solutions === 1 && solution && gattaiSolutionFits(puzzle, solution);
  return {
    clues,
    solutions,
    unique: solutions === 1,
    complete: true,
    solution: ok ? solution : null,
    ok: Boolean(ok),
  };
}
