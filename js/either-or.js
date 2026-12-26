// Either Or Sudoku: 144 orthogonal border clues, 0 cell givens.
// Characters 0..71 are row borders; 72..143 are column-major column borders.

export const EITHER_OR_BORDERS = 144;

const BORDERS = [];
const PEERS = Array.from({ length: 81 }, () => []);
const UNITS = [];

for (let i = 0; i < 9; i++) {
  UNITS.push(Array.from({ length: 9 }, (_, j) => i * 9 + j));
  UNITS.push(Array.from({ length: 9 }, (_, j) => j * 9 + i));
  const box = [];
  const br = Math.floor(i / 3) * 3;
  const bc = (i % 3) * 3;
  for (let r = 0; r < 3; r++) for (let c = 0; c < 3; c++) box.push((br + r) * 9 + bc + c);
  UNITS.push(box);
}
for (let cell = 0; cell < 81; cell++) {
  const seen = new Set([cell]);
  const row = Math.floor(cell / 9);
  const col = cell % 9;
  for (let i = 0; i < 9; i++) {
    seen.add(row * 9 + i);
    seen.add(i * 9 + col);
  }
  const br = Math.floor(row / 3) * 3;
  const bc = Math.floor(col / 3) * 3;
  for (let r = 0; r < 3; r++) for (let c = 0; c < 3; c++) seen.add((br + r) * 9 + bc + c);
  seen.delete(cell);
  PEERS[cell] = [...seen];
}
for (let r = 0; r < 9; r++) {
  for (let c = 0; c < 8; c++) BORDERS.push({ a: r * 9 + c, b: r * 9 + c + 1 });
}
for (let c = 0; c < 9; c++) {
  for (let r = 0; r < 8; r++) BORDERS.push({ a: r * 9 + c, b: (r + 1) * 9 + c });
}

function sharesHouse(a, b) {
  const rowA = Math.floor(a / 9);
  const colA = a % 9;
  const rowB = Math.floor(b / 9);
  const colB = b % 9;
  return rowA === rowB || colA === colB || (Math.floor(rowA / 3) === Math.floor(rowB / 3) && Math.floor(colA / 3) === Math.floor(colB / 3));
}

const COMMON = BORDERS.map(({ a, b }) => {
  const peers = [];
  for (let cell = 0; cell < 81; cell++) {
    if (cell !== a && cell !== b && sharesHouse(cell, a) && sharesHouse(cell, b)) peers.push(cell);
  }
  return peers;
});

export function eitherOrBorder(index) {
  return BORDERS[index];
}

export function eitherOrClueCount(puzzle) {
  let n = 0;
  for (let i = 0; i < 144; i++) if (puzzle[i]) n++;
  return n;
}

export function eitherOrPuzzleToString(puzzle) {
  let text = "";
  for (let i = 0; i < 144; i++) text += puzzle[i] ? String(puzzle[i]) : "0";
  return text;
}

export function eitherOrSolutionToString(solution) {
  let text = "";
  for (let i = 0; i < 81; i++) text += String(solution[i]);
  return text;
}

export function eitherOrStringToPuzzle(text) {
  const raw = String(text || "").replace(/\s+/g, "");
  if (raw.length !== 144) throw new Error("Either Or puzzle must be 144 characters");
  const puzzle = new Uint8Array(144);
  for (let i = 0; i < 144; i++) {
    const ch = raw[i];
    if (ch === "0" || ch === ".") puzzle[i] = 0;
    else if (ch >= "1" && ch <= "9") puzzle[i] = ch.charCodeAt(0) - 48;
    else throw new Error("Invalid Either Or character");
  }
  return puzzle;
}

export function eitherOrStringToSolution(text) {
  const raw = String(text || "").replace(/\s+/g, "");
  if (raw.length !== 81) throw new Error("Either Or solution must be 81 characters");
  const solution = new Uint8Array(81);
  for (let i = 0; i < 81; i++) {
    const ch = raw[i];
    if (ch < "1" || ch > "9") throw new Error("Invalid Either Or solution");
    solution[i] = ch.charCodeAt(0) - 48;
  }
  return solution;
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

function assign(cand, val, cell, bit) {
  if (val[cell]) return val[cell] === 32 - Math.clz32(bit);
  cand[cell] = bit;
  val[cell] = 32 - Math.clz32(bit);
  for (const peer of PEERS[cell]) {
    if (val[peer] === val[cell]) return false;
    if (!val[peer] && cand[peer] & bit) {
      cand[peer] &= ~bit;
      if (!cand[peer]) return false;
    }
  }
  return true;
}

function propagate(cand, val) {
  let changed = true;
  while (changed) {
    changed = false;
    for (let c = 0; c < 81; c++) {
      if (val[c]) continue;
      if (!cand[c]) return false;
      if ((cand[c] & (cand[c] - 1)) === 0) {
        if (!assign(cand, val, c, cand[c])) return false;
        changed = true;
      }
    }
    if (changed) continue;
    for (let b = 0; b < 144; b++) {
      const digit = propagate.clues[b];
      if (!digit) continue;
      const { a, b: other } = BORDERS[b];
      const bit = 1 << (digit - 1);
      const aHas = Boolean(cand[a] & bit);
      const bHas = Boolean(cand[other] & bit);
      if (!aHas && !bHas) return false;
      if (!aHas) {
        if (cand[other] !== bit) {
          if (!assign(cand, val, other, bit)) return false;
          changed = true;
        }
      } else if (!bHas && cand[a] !== bit) {
        if (!assign(cand, val, a, bit)) return false;
        changed = true;
      }
    }
    if (changed) continue;
    for (const unit of UNITS) {
      let once = 0;
      let twice = 0;
      for (const cell of unit) {
        const mask = cand[cell];
        twice |= once & mask;
        once |= mask;
      }
      if (once !== 0x1ff) return false;
      const singles = once & ~twice;
      if (!singles) continue;
      for (const cell of unit) {
        if (val[cell]) continue;
        const forced = cand[cell] & singles;
        if (!forced) continue;
        if (forced & (forced - 1)) return false;
        if (!assign(cand, val, cell, forced)) return false;
        changed = true;
      }
    }
    if (changed) continue;
    for (let box = 0; box < 9; box++) {
      const br = Math.floor(box / 3) * 3;
      const bc = (box % 3) * 3;
      for (let digit = 1; digit <= 9; digit++) {
        const bit = 1 << (digit - 1);
        let rows = 0;
        let cols = 0;
        let count = 0;
        for (let rr = 0; rr < 3; rr++) {
          for (let cc = 0; cc < 3; cc++) {
            if (cand[(br + rr) * 9 + bc + cc] & bit) {
              rows |= 1 << rr;
              cols |= 1 << cc;
              count++;
            }
          }
        }
        if (!count) continue;
        if (rows && (rows & (rows - 1)) === 0) {
          const row = br + (31 - Math.clz32(rows));
          for (let c = 0; c < 9; c++) {
            if (c >= bc && c < bc + 3) continue;
            const cell = row * 9 + c;
            if (!val[cell] && cand[cell] & bit) {
              cand[cell] &= ~bit;
              if (!cand[cell]) return false;
              changed = true;
            }
          }
        }
        if (cols && (cols & (cols - 1)) === 0) {
          const col = bc + (31 - Math.clz32(cols));
          for (let r = 0; r < 9; r++) {
            if (r >= br && r < br + 3) continue;
            const cell = r * 9 + col;
            if (!val[cell] && cand[cell] & bit) {
              cand[cell] &= ~bit;
              if (!cand[cell]) return false;
              changed = true;
            }
          }
        }
      }
    }
  }
  return true;
}

function search(cand, val, clues, limit, found) {
  propagate.clues = clues;
  if (!propagate(cand, val)) return;
  let best = -1;
  let bestCount = 10;
  for (let i = 0; i < 81; i++) {
    if (val[i]) continue;
    const count = popcnt(cand[i]);
    if (count < bestCount) {
      best = i;
      bestCount = count;
      if (count === 2) break;
    }
  }
  if (best < 0) {
    for (let b = 0; b < 144; b++) {
      if (!clues[b]) continue;
      const { a, b: other } = BORDERS[b];
      if (val[a] !== clues[b] && val[other] !== clues[b]) return;
    }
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
      if (!nextVal[peer]) {
        nextCand[peer] &= ~(1 << (digit - 1));
        if (!nextCand[peer]) {
          ok = false;
          break;
        }
      }
    }
    if (ok) search(nextCand, nextVal, clues, limit, found);
  }
}

function startState(clues) {
  const cand = new Uint16Array(81);
  const val = new Uint8Array(81);
  cand.fill(0x1ff);
  for (let b = 0; b < 144; b++) {
    if (!clues[b]) continue;
    const bit = 1 << (clues[b] - 1);
    for (const cell of COMMON[b]) cand[cell] &= ~bit;
  }
  return { cand, val };
}

export function solveEitherOr(puzzle) {
  const { cand, val } = startState(puzzle);
  const found = [];
  search(cand, val, puzzle, 1, found);
  return found[0] || null;
}

export function verifyEitherOr(puzzle) {
  const clues = eitherOrClueCount(puzzle);
  const { cand, val } = startState(puzzle);
  const found = [];
  search(cand, val, puzzle, 2, found);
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

export function eitherOrSolutionFits(puzzle, solution) {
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
  for (let b = 0; b < 144; b++) {
    if (!puzzle[b]) continue;
    const { a, b: other } = BORDERS[b];
    if (solution[a] !== puzzle[b] && solution[other] !== puzzle[b]) return false;
  }
  return true;
}
