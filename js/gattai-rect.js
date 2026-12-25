// Gattai rectangle: two overlapping 9x9 grids on a 12x9 frame.
// Index = row * 9 + column. Every cell is active.

export const GATTAI_RECT_SIZE = 108;

function buildUnits() {
  const units = [];
  for (let row = 0; row < 12; row++) {
    units.push(Array.from({ length: 9 }, (_, column) => row * 9 + column));
  }
  for (const rowOffset of [0, 3]) {
    for (let column = 0; column < 9; column++) {
      units.push(Array.from({ length: 9 }, (_, row) => (rowOffset + row) * 9 + column));
    }
  }
  for (let band = 0; band < 4; band++) {
    for (let boxColumn = 0; boxColumn < 3; boxColumn++) {
      units.push(
        Array.from({ length: 9 }, (_, cell) => (band * 3 + Math.floor(cell / 3)) * 9 + boxColumn * 3 + (cell % 3))
      );
    }
  }
  return units;
}

export const GATTAI_RECT_UNITS = buildUnits();
export const GATTAI_RECT_ACTIVE = Array.from({ length: 108 }, (_, index) => index);

const PEERS = Array.from({ length: 108 }, () => []);
for (const unit of GATTAI_RECT_UNITS) {
  for (const cell of unit) {
    for (const other of unit) {
      if (other !== cell && !PEERS[cell].includes(other)) PEERS[cell].push(other);
    }
  }
}

export function gattaiRectClueCount(puzzle) {
  let n = 0;
  for (let i = 0; i < 108; i++) if (puzzle[i]) n++;
  return n;
}

export function gattaiRectClueSplit(puzzle) {
  let top = 0;
  let overlap = 0;
  let bottom = 0;
  for (let i = 0; i < 108; i++) {
    if (!puzzle[i]) continue;
    const row = (i / 9) | 0;
    if (row < 3) top++;
    else if (row < 9) overlap++;
    else bottom++;
  }
  return { top, overlap, bottom };
}

export function gattaiRectPuzzleToString(puzzle) {
  let text = "";
  for (let i = 0; i < 108; i++) text += puzzle[i] ? String(puzzle[i]) : ".";
  return text;
}

export function gattaiRectStringToPuzzle(text) {
  if (typeof text !== "string" || text.length !== 108) throw new Error("Gattai rectangle string must be 108 characters");
  const puzzle = new Uint8Array(108);
  for (let i = 0; i < 108; i++) {
    const ch = text[i];
    if (ch === "." || ch === "0") puzzle[i] = 0;
    else if (ch >= "1" && ch <= "9") puzzle[i] = ch.charCodeAt(0) - 48;
    else throw new Error("Invalid Gattai rectangle character");
  }
  return puzzle;
}

function candidates(values, index) {
  const used = new Set();
  for (const peer of PEERS[index]) if (values[peer]) used.add(values[peer]);
  const possible = [];
  for (let digit = 1; digit <= 9; digit++) if (!used.has(digit)) possible.push(digit);
  return possible;
}

export function gattaiRectSolutionFits(puzzle, solution) {
  for (const unit of GATTAI_RECT_UNITS) {
    let seen = 0;
    for (const cell of unit) {
      const digit = solution[cell];
      if (digit < 1 || digit > 9) return false;
      const bit = 1 << (digit - 1);
      if (seen & bit) return false;
      seen |= bit;
    }
  }
  for (let i = 0; i < 108; i++) {
    if (puzzle[i] && puzzle[i] !== solution[i]) return false;
  }
  return true;
}

export function solveGattaiRect(puzzle) {
  const checked = verifyGattaiRect(puzzle);
  if (checked.solutions === 1) return checked.solution;
  if (checked.solutions === 0) return null;
  const values = Uint8Array.from(puzzle);
  for (let i = 0; i < 108; i++) {
    if (!values[i]) continue;
    for (const peer of PEERS[i]) {
      if (values[peer] === values[i]) return null;
    }
  }
  let solution = null;
  function search() {
    if (solution) return;
    let best = -1;
    let options = null;
    for (let index = 0; index < 108; index++) {
      if (values[index]) continue;
      const possible = candidates(values, index);
      if (!possible.length) return;
      if (!options || possible.length < options.length) {
        best = index;
        options = possible;
      }
    }
    if (best < 0) {
      solution = values.slice();
      return;
    }
    for (const digit of options) {
      values[best] = digit;
      search();
      values[best] = 0;
      if (solution) return;
    }
  }
  search();
  if (!solution || !gattaiRectSolutionFits(puzzle, solution)) return null;
  return solution;
}

export function verifyGattaiRect(puzzle) {
  const clues = gattaiRectClueCount(puzzle);
  const values = Uint8Array.from(puzzle);
  for (let i = 0; i < 108; i++) {
    if (!values[i]) continue;
    for (const peer of PEERS[i]) {
      if (values[peer] === values[i]) {
        return { clues, solutions: 0, unique: false, complete: true, solution: null, ok: false };
      }
    }
  }
  const found = [];
  function search() {
    if (found.length >= 2) return;
    let best = -1;
    let options = null;
    for (let index = 0; index < 108; index++) {
      if (values[index]) continue;
      const possible = candidates(values, index);
      if (!possible.length) return;
      if (!options || possible.length < options.length) {
        best = index;
        options = possible;
      }
    }
    if (best < 0) {
      found.push(values.slice());
      return;
    }
    for (const digit of options) {
      values[best] = digit;
      search();
      values[best] = 0;
      if (found.length >= 2) return;
    }
  }
  search();
  const solution = found.length === 1 ? found[0] : null;
  const ok = Boolean(solution && gattaiRectSolutionFits(puzzle, solution));
  return {
    clues,
    solutions: found.length,
    unique: found.length === 1,
    complete: true,
    solution: ok ? solution : null,
    ok,
  };
}
