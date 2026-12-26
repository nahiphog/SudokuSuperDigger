// Intersection Sums, Products, and Pencilmarks.
// 81 comma-separated clues. A clue constrains only orthogonal neighbours.

export const INTERSECTION_MODES = {
  intersection_sum: "sum",
  intersection_product: "product",
  intersection_pencilmark: "pencilmark",
};

const UNITS = [];
const PEERS = Array.from({ length: 81 }, () => []);
const NEIGHBOURS = [];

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
  const neighbours = [];
  if (row > 0) neighbours.push(cell - 9);
  if (col > 0) neighbours.push(cell - 1);
  if (col < 8) neighbours.push(cell + 1);
  if (row < 8) neighbours.push(cell + 9);
  NEIGHBOURS[cell] = neighbours;
}

export function isIntersectionVariant(variant) {
  return Boolean(INTERSECTION_MODES[variant]);
}

export function intersectionMode(variant) {
  const mode = INTERSECTION_MODES[variant];
  if (!mode) throw new Error("Unknown intersection variant");
  return mode;
}

export function intersectionModeIndex(variant) {
  const mode = intersectionMode(variant);
  return mode === "sum" ? 0 : mode === "product" ? 1 : 2;
}

export function orthogonalNeighbours(cell) {
  return NEIGHBOURS[cell].slice();
}

function sees(a, b) {
  return a !== b && PEERS[a].includes(b);
}

export function clueValue(digits, mode) {
  if (mode === "pencilmark") return Number([...digits].sort((a, b) => a - b).join(""));
  return digits.reduce((value, digit) => (mode === "sum" ? value + digit : value * digit), mode === "sum" ? 0 : 1);
}

export function intersectionClues(solution, mode) {
  return Array.from(solution, (_, cell) => clueValue(NEIGHBOURS[cell].map((n) => solution[n]), mode));
}

export function intersectionPuzzleToString(puzzle) {
  return Array.from(puzzle, (value) => String(value || 0)).join(",");
}

export function intersectionSolutionToString(solution) {
  return Array.from(solution, (digit) => String(digit)).join("");
}

function pencilmarkDigits(value, length) {
  const text = String(value);
  if (!/^[1-9]+$/.test(text) || text.length !== length) return null;
  return [...text].map(Number);
}

export function intersectionStringToPuzzle(text, mode) {
  const parts = String(text || "")
    .trim()
    .split(",")
    .map((part) => part.trim());
  if (parts.length !== 81) throw new Error("Enter exactly 81 comma-separated clues, using 0 for empty cells.");
  const puzzle = new Uint16Array(81);
  for (let cell = 0; cell < 81; cell++) {
    const part = parts[cell];
    if (!/^\d+$/.test(part)) throw new Error("Clues must be non-negative whole numbers.");
    const value = Number(part);
    const n = NEIGHBOURS[cell].length;
    if (value === 0) continue;
    if (mode === "pencilmark") {
      const digits = pencilmarkDigits(value, n);
      if (!digits) throw new Error("Pencilmark clues must contain one digit from 1–9 per orthogonal neighbour.");
      puzzle[cell] = clueValue(digits, mode);
    } else {
      const max = mode === "sum" ? n * 9 : 9 ** n;
      if (!Number.isSafeInteger(value) || value > max) throw new Error("Clue exceeds the possible value.");
      puzzle[cell] = value;
    }
  }
  return puzzle;
}

export function intersectionClueCount(puzzle) {
  let n = 0;
  for (let i = 0; i < 81; i++) if (puzzle[i]) n++;
  return n;
}

const TUPLES = NEIGHBOURS.map((ns, cell) => {
  const tuples = [];
  const digits = new Array(ns.length);
  const walk = (index) => {
    if (index === ns.length) {
      tuples.push(digits.slice());
      return;
    }
    for (let digit = 1; digit <= 9; digit++) {
      let blocked = false;
      for (let j = 0; j < index; j++) {
        if (digits[j] === digit && sees(ns[j], ns[index])) {
          blocked = true;
          break;
        }
      }
      if (blocked) continue;
      digits[index] = digit;
      walk(index + 1);
    }
  };
  walk(0);
  return tuples;
});

function bitCount(mask) {
  let n = 0;
  for (let m = mask; m; m &= m - 1) n++;
  return n;
}

function lowestDigit(mask) {
  for (let d = 1; d <= 9; d++) if (mask & (1 << (d - 1))) return d;
  return 0;
}

function pencilCounts(target, length) {
  const counts = new Uint8Array(10);
  const text = String(target);
  if (text.length !== length) return null;
  for (const ch of text) counts[Number(ch)]++;
  return counts;
}

function matchingTuples(puzzle, mode) {
  return Array.from(puzzle, (target, cell) => {
    if (!target) return null;
    return TUPLES[cell].filter((digits) => clueValue(digits, mode) === target);
  });
}

function enumerateSupports(cell, tuples, cand, values) {
  const ns = NEIGHBOURS[cell];
  const support = [0, 0, 0, 0];
  let any = false;
  for (const digits of tuples) {
    let ok = true;
    for (let i = 0; i < ns.length; i++) {
      const mask = values[ns[i]] ? 1 << (values[ns[i]] - 1) : cand[ns[i]];
      if (!(mask & (1 << (digits[i] - 1)))) {
        ok = false;
        break;
      }
    }
    if (!ok) continue;
    any = true;
    for (let i = 0; i < ns.length; i++) support[i] |= 1 << (digits[i] - 1);
  }
  return any ? support : null;
}

function assign(cell, digit, cand, values) {
  const bit = 1 << (digit - 1);
  if (values[cell]) return values[cell] === digit;
  if (!(cand[cell] & bit)) return false;
  values[cell] = digit;
  cand[cell] = bit;
  for (const peer of PEERS[cell]) {
    if (values[peer] === digit) return false;
    if (!values[peer] && cand[peer] & bit) {
      cand[peer] &= ~bit;
      if (!cand[peer]) return false;
    }
  }
  return true;
}

const CLUES_TOUCHING = Array.from({ length: 81 }, (_, cell) => {
  const list = [];
  for (let clue = 0; clue < 81; clue++) if (NEIGHBOURS[clue].includes(cell)) list.push(clue);
  return list;
});

function propagate(puzzle, mode, cand, values, tuples) {
  const dirty = new Uint8Array(81);
  dirty.fill(1);
  for (;;) {
    let progress = false;
    for (let cell = 0; cell < 81; cell++) {
      if (values[cell]) continue;
      if (!cand[cell]) return false;
      if ((cand[cell] & (cand[cell] - 1)) === 0) {
        if (!assign(cell, lowestDigit(cand[cell]), cand, values)) return false;
        for (const peer of PEERS[cell]) for (const clue of CLUES_TOUCHING[peer]) dirty[clue] = 1;
        for (const clue of CLUES_TOUCHING[cell]) dirty[clue] = 1;
        progress = true;
      }
    }
    for (const unit of UNITS) {
      let once = 0;
      let twice = 0;
      for (const cell of unit) {
        const mask = values[cell] ? 1 << (values[cell] - 1) : cand[cell];
        twice |= once & mask;
        once |= mask;
      }
      if (once !== 0x1ff) return false;
      const hidden = once & ~twice;
      for (const cell of unit) {
        if (values[cell]) continue;
        const hit = cand[cell] & hidden;
        if (!hit) continue;
        if (hit & (hit - 1)) return false;
        if (cand[cell] !== hit) {
          cand[cell] = hit;
          for (const clue of CLUES_TOUCHING[cell]) dirty[clue] = 1;
          progress = true;
        }
      }
    }
    for (let cell = 0; cell < 81; cell++) {
      if (!dirty[cell] || !puzzle[cell]) continue;
      dirty[cell] = 0;
      const support = enumerateSupports(cell, tuples[cell], cand, values);
      if (!support) return false;
      const ns = NEIGHBOURS[cell];
      for (let i = 0; i < ns.length; i++) {
        const n = ns[i];
        if (values[n]) {
          if (!(support[i] & (1 << (values[n] - 1)))) return false;
          continue;
        }
        const next = cand[n] & support[i];
        if (!next) return false;
        if (next !== cand[n]) {
          cand[n] = next;
          for (const clue of CLUES_TOUCHING[n]) dirty[clue] = 1;
          progress = true;
        }
      }
    }
    if (!progress) return true;
  }
}

function search(puzzle, mode, limit, solutions) {
  const cand = new Uint16Array(81);
  const values = new Uint8Array(81);
  cand.fill(0x1ff);
  const tuples = matchingTuples(puzzle, mode);
  if (!propagate(puzzle, mode, cand, values, tuples)) return 0;
  const dfs = () => {
    if (solutions.length >= limit) return;
    let best = -1;
    let bestCount = 10;
    for (let i = 0; i < 81; i++) {
      if (values[i]) continue;
      const count = bitCount(cand[i]);
      if (count < bestCount) {
        bestCount = count;
        best = i;
        if (count === 2) break;
      }
    }
    if (best < 0) {
      solutions.push(values.slice());
      return;
    }
    const snapshotCand = cand.slice();
    const snapshotVal = values.slice();
    let mask = cand[best];
    while (mask) {
      const bit = mask & -mask;
      mask ^= bit;
      const digit = 31 - Math.clz32(bit) + 1;
      cand.set(snapshotCand);
      values.set(snapshotVal);
      if (assign(best, digit, cand, values) && propagate(puzzle, mode, cand, values, tuples)) dfs();
      if (solutions.length >= limit) return;
    }
    cand.set(snapshotCand);
    values.set(snapshotVal);
  };
  dfs();
  return solutions.length;
}

export function solveIntersection(puzzle, mode) {
  const solutions = [];
  search(puzzle, mode, 1, solutions);
  return solutions[0] || null;
}

export function verifyIntersection(puzzle, mode) {
  const clues = intersectionClueCount(puzzle);
  const solutions = [];
  const count = search(puzzle, mode, 2, solutions);
  const solution = solutions[0] || null;
  const unique = count === 1;
  return {
    clues,
    solutions: count,
    unique,
    complete: clues > 0,
    solution,
    ok: Boolean(unique && solution),
  };
}

export function intersectionSolutionFits(puzzle, solution, mode) {
  if (!solution || solution.length !== 81) return false;
  for (const unit of UNITS) {
    const seen = new Set();
    for (const cell of unit) {
      const digit = solution[cell];
      if (digit < 1 || digit > 9 || seen.has(digit)) return false;
      seen.add(digit);
    }
  }
  const calculated = intersectionClues(solution, mode);
  for (let i = 0; i < 81; i++) if (puzzle[i] && puzzle[i] !== calculated[i]) return false;
  return true;
}
