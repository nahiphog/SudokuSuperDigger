// Pencilmark 2 and Pencilmark 3.
// A cell is empty, or it holds exactly K candidate digits that include the solution digit.
// Masks use bit (digit - 1). Zero means the cell is unmarked.

const ALL = 0x1ff;

export const PENCILMARK_VARIANTS = ["pencilmark-2", "pencilmark-3"];

const ALIASES = {
  pencilmark: "pencilmark-2",
  pencilmark2: "pencilmark-2",
  "pencilmark-2": "pencilmark-2",
  pencilmark3: "pencilmark-3",
  "pencilmark-3": "pencilmark-3",
};

export function canonicalVariant(variant) {
  return ALIASES[variant] || variant;
}

export function isPencilmarkVariant(variant) {
  const id = canonicalVariant(variant);
  return id === "pencilmark-2" || id === "pencilmark-3";
}

export function pencilmarkSize(variant) {
  return canonicalVariant(variant) === "pencilmark-3" ? 3 : 2;
}

export function pencilmarkTitle(variant) {
  return pencilmarkSize(variant) === 3 ? "Pencilmark 3" : "Pencilmark 2";
}

function popcount(mask) {
  let n = 0;
  let x = mask;
  while (x) {
    n++;
    x &= x - 1;
  }
  return n;
}

export function pencilmarkDigits(mask) {
  const digits = [];
  for (let digit = 1; digit <= 9; digit++) if (mask & (1 << (digit - 1))) digits.push(digit);
  return digits;
}

export function pencilmarkLabel(mask) {
  return pencilmarkDigits(mask).join("");
}

export function pencilmarkClueCount(puzzle) {
  let n = 0;
  for (let i = 0; i < 81; i++) if (puzzle[i]) n++;
  return n;
}

export function pencilmarkPuzzleToString(puzzle) {
  return Array.from({ length: 81 }, (_, i) => (puzzle[i] ? pencilmarkLabel(puzzle[i]) : ".")).join(",");
}

export function pencilmarkSolutionToString(solution) {
  let text = "";
  for (let i = 0; i < 81; i++) text += String(solution[i]);
  return text;
}

function maskFromToken(token, size) {
  if (!token || token === "." || token === "0") return 0;
  if (!/^[1-9]+$/.test(token)) throw new Error("Pencilmark cells must be . or distinct digits from 1 to 9.");
  const seen = new Set();
  let mask = 0;
  for (const ch of token) {
    if (seen.has(ch)) throw new Error("A pencilmark cell cannot repeat a digit.");
    seen.add(ch);
    mask |= 1 << (ch.charCodeAt(0) - 49);
  }
  if (popcount(mask) !== size) {
    throw new Error(`Each marked cell must hold exactly ${size} candidates.`);
  }
  return mask;
}

export function pencilmarkStringToPuzzle(text, size) {
  const raw = String(text || "").trim();
  if (!raw) throw new Error("Pencilmark puzzle is empty.");
  const parts = raw.includes(",") ? raw.split(",").map((part) => part.trim()) : null;
  if (!parts || parts.length !== 81) {
    throw new Error("Pencilmark puzzle must be 81 comma-separated cells.");
  }
  const puzzle = new Uint16Array(81);
  for (let i = 0; i < 81; i++) puzzle[i] = maskFromToken(parts[i], size);
  return puzzle;
}

export function pencilmarkSeedToString(puzzle) {
  return Array.from({ length: 81 }, (_, i) => (puzzle[i] ? pencilmarkLabel(puzzle[i]) : ".")).join(",");
}

export function pencilmarkSeedFromString(text, size) {
  const raw = String(text || "").trim();
  if (!raw) return new Uint16Array(81);
  const compact = raw.replace(/\s+/g, "");
  if (!compact.includes(",") && compact.length === 81 && /^[1-9.0]+$/.test(compact)) {
    throw new Error("A completed solution is 81 digits. Pencilmark cells use 81 comma-separated marks.");
  }
  const parts = raw.split(",").map((part) => part.trim());
  if (parts.length !== 81) throw new Error("Pencilmark starting grid must be 81 comma-separated cells.");
  const puzzle = new Uint16Array(81);
  for (let i = 0; i < 81; i++) {
    const token = parts[i];
    if (!token || token === "." || token === "0") {
      puzzle[i] = 0;
      continue;
    }
    if (!/^[1-9]+$/.test(token)) throw new Error("Pencilmark cells must be . or digits from 1 to 9.");
    const seen = new Set();
    let mask = 0;
    for (const ch of token) {
      if (seen.has(ch)) throw new Error("A pencilmark cell cannot repeat a digit.");
      seen.add(ch);
      mask |= 1 << (ch.charCodeAt(0) - 49);
    }
    if (popcount(mask) > size) throw new Error(`Each marked cell can hold at most ${size} candidates.`);
    puzzle[i] = mask;
  }
  return puzzle;
}

export function pencilmarkMarksComplete(puzzle, size) {
  for (let i = 0; i < 81; i++) {
    if (puzzle[i] && popcount(puzzle[i]) !== size) return false;
  }
  return true;
}

export function looksLikePencilmarkPuzzle(text) {
  const raw = String(text || "").trim();
  return raw.includes(",") || /[1-9]{2,}/.test(raw);
}

const UNITS = [];
const PEERS = Array.from({ length: 81 }, () => []);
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
  const seen = new Set();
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

function validMarks(puzzle, size) {
  for (let i = 0; i < 81; i++) {
    const mask = puzzle[i] || 0;
    if (!mask) continue;
    if (mask & ~ALL) return false;
    if (popcount(mask) !== size) return false;
  }
  return true;
}

function search(puzzle, limit) {
  const cand = new Uint16Array(81);
  const grid = new Uint8Array(81);
  for (let i = 0; i < 81; i++) cand[i] = puzzle[i] ? puzzle[i] : ALL;
  let solutions = 0;
  let first = null;

  const place = (cell, digit) => {
    const bit = 1 << (digit - 1);
    if (!(cand[cell] & bit)) return null;
    const saved = [];
    grid[cell] = digit;
    cand[cell] = bit;
    for (const peer of PEERS[cell]) {
      if (grid[peer] === digit) return null;
      if (cand[peer] & bit) {
        saved.push(peer, cand[peer]);
        cand[peer] &= ~bit;
        if (!cand[peer]) {
          for (let k = 0; k < saved.length; k += 2) cand[saved[k]] = saved[k + 1];
          grid[cell] = 0;
          return null;
        }
      }
    }
    return saved;
  };

  const undo = (cell, saved) => {
    grid[cell] = 0;
    for (let k = 0; k < saved.length; k += 2) cand[saved[k]] = saved[k + 1];
  };

  const dfs = () => {
    if (solutions >= limit) return;
    let best = -1;
    let bestCount = 10;
    for (let i = 0; i < 81; i++) {
      if (grid[i]) continue;
      const count = popcount(cand[i]);
      if (!count) return;
      if (count < bestCount) {
        bestCount = count;
        best = i;
        if (count === 1) break;
      }
    }
    if (best < 0) {
      solutions++;
      if (!first) first = Uint8Array.from(grid);
      return;
    }
    let bits = cand[best];
    while (bits) {
      const bit = bits & -bits;
      bits ^= bit;
      const digit = 32 - Math.clz32(bit);
      const savedCand = cand[best];
      const saved = place(best, digit);
      cand[best] = savedCand;
      if (saved) {
        dfs();
        undo(best, saved);
        cand[best] = savedCand;
        if (solutions >= limit) return;
      }
    }
  };

  dfs();
  return { solutions, solution: first };
}

export function solvePencilmark(puzzle, size) {
  if (!validMarks(puzzle, size)) return null;
  const found = search(puzzle, 1);
  return found.solution;
}

export function verifyPencilmark(puzzle, size) {
  if (!validMarks(puzzle, size)) {
    return { ok: false, complete: true, unique: false, solutions: 0, clues: pencilmarkClueCount(puzzle), solution: null };
  }
  const found = search(puzzle, 2);
  const clues = pencilmarkClueCount(puzzle);
  return {
    ok: found.solutions === 1,
    complete: true,
    unique: found.solutions === 1,
    solutions: found.solutions,
    clues,
    solution: found.solutions === 1 ? found.solution : found.solution,
  };
}

export function pencilmarkSolutionFits(puzzle, solution, size) {
  if (!solution || solution.length !== 81) return false;
  if (!validMarks(puzzle, size)) return false;
  for (const unit of UNITS) {
    const seen = new Set();
    for (const cell of unit) {
      const digit = solution[cell];
      if (digit < 1 || digit > 9 || seen.has(digit)) return false;
      seen.add(digit);
    }
  }
  for (let i = 0; i < 81; i++) {
    if (puzzle[i] && !(puzzle[i] & (1 << (solution[i] - 1)))) return false;
  }
  return true;
}

export function pencilmarkSolutionGrid(text) {
  const raw = String(text || "").replace(/\s+/g, "");
  if (raw.length !== 81) return null;
  const grid = new Uint8Array(81);
  for (let i = 0; i < 81; i++) {
    const ch = raw[i];
    if (ch < "1" || ch > "9") return null;
    grid[i] = ch.charCodeAt(0) - 48;
  }
  return grid;
}
