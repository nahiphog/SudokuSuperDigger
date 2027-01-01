// Edges variants: Sandwich, Edge difference, Skyscraper, X-sums, and Sum before nine.
// Outside-clue rules follow nahiphog/SandwichSudoku. This file does not copy the vendored sudokUI engine.
// Absent clues are -1 and impose no constraint. Zero is a real clue for Sandwich and Sum before nine.

export const EDGES_VARIANTS = ["sandwich", "edge-difference", "skyscraper", "x-sums", "sum-before-nine"];

const ALL = 0x1ff;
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

export function isEdgesVariant(variant) {
  return EDGES_VARIANTS.includes(variant);
}

export function edgesFourSided(variant) {
  return variant === "skyscraper" || variant === "x-sums" || variant === "sum-before-nine";
}

export function edgesClueSlots(variant) {
  return edgesFourSided(variant) ? 36 : 18;
}

export function edgesTitle(variant) {
  return {
    sandwich: "Sandwich",
    "edge-difference": "Edge difference",
    skyscraper: "Skyscraper",
    "x-sums": "X-sums",
    "sum-before-nine": "Sum before nine",
  }[variant];
}

export function edgesClueMin(variant) {
  return variant === "sandwich" || variant === "sum-before-nine" ? 0 : 1;
}

export function edgesClueMax(variant) {
  return { sandwich: 35, "edge-difference": 8, skyscraper: 9, "x-sums": 45, "sum-before-nine": 36 }[variant];
}

function bit(digit) {
  return 1 << (digit - 1);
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

function digitsOf(mask) {
  const digits = [];
  for (let digit = 1; digit <= 9; digit++) if (mask & bit(digit)) digits.push(digit);
  return digits;
}

export function edgesClueCells(index) {
  if (index < 9) return Array.from({ length: 9 }, (_, j) => index * 9 + j);
  if (index < 18) return Array.from({ length: 9 }, (_, j) => j * 9 + (index - 9));
  if (index < 27) return Array.from({ length: 9 }, (_, j) => (index - 18) * 9 + (8 - j));
  return Array.from({ length: 9 }, (_, j) => (8 - j) * 9 + (index - 27));
}

export function sandwichSum(line) {
  const a = line.indexOf(1);
  const b = line.indexOf(9);
  if (a < 0 || b < 0) throw new Error("A complete line needs 1 and 9.");
  let sum = 0;
  for (let i = Math.min(a, b) + 1; i < Math.max(a, b); i++) sum += line[i];
  return sum;
}

export function edgeDifference(line) {
  return Math.abs(line[0] - line[8]);
}

export function visibleBuildings(line) {
  let tallest = 0;
  let visible = 0;
  for (const height of line) {
    if (height > tallest) {
      tallest = height;
      visible++;
    }
  }
  return visible;
}

export function xSum(line) {
  let sum = 0;
  const length = line[0];
  for (let i = 0; i < length; i++) sum += line[i];
  return sum;
}

export function sumBeforeNine(line) {
  const end = line.indexOf(9);
  if (end < 0) throw new Error("A complete line needs 9.");
  let sum = 0;
  for (let i = 0; i < end; i++) sum += line[i];
  return sum;
}

export function edgesClueValue(variant, line) {
  if (variant === "sandwich") return sandwichSum(line);
  if (variant === "edge-difference") return edgeDifference(line);
  if (variant === "skyscraper") return visibleBuildings(line);
  if (variant === "x-sums") return xSum(line);
  return sumBeforeNine(line);
}

export function edgesCluesFor(values, variant) {
  const clues = new Int16Array(36);
  clues.fill(-1);
  const slots = edgesClueSlots(variant);
  for (let index = 0; index < slots; index++) {
    clues[index] = edgesClueValue(variant, edgesClueCells(index).map((cell) => values[cell]));
  }
  return clues;
}

export function edgesInsideCount(grid) {
  let n = 0;
  for (let i = 0; i < 81; i++) if (grid[i]) n++;
  return n;
}

export function edgesOutsideCount(clues, variant) {
  let n = 0;
  const slots = edgesClueSlots(variant);
  for (let i = 0; i < slots; i++) if (clues[i] >= 0) n++;
  return n;
}

export function edgesObjective(grid, clues, variant) {
  return edgesInsideCount(grid) + edgesOutsideCount(clues, variant);
}

function sideText(clues, start) {
  return Array.from({ length: 9 }, (_, i) => (clues[start + i] >= 0 ? String(clues[start + i]) : ".")).join(",");
}

export function edgesPuzzleToString(puzzle) {
  let inside = "";
  for (let i = 0; i < 81; i++) inside += puzzle.grid[i] ? String(puzzle.grid[i]) : ".";
  return `${inside}|${sideText(puzzle.clues, 0)}|${sideText(puzzle.clues, 9)}|${sideText(puzzle.clues, 18)}|${sideText(puzzle.clues, 27)}`;
}

export function edgesSolutionToString(solution) {
  let text = "";
  for (let i = 0; i < 81; i++) text += String(solution[i]);
  return text;
}

function parseSide(text, variant, start) {
  const clues = [];
  const parts = String(text || "").split(",").map((part) => part.trim());
  if (parts.length !== 9) throw new Error("Each outside side must list 9 clues.");
  const min = edgesClueMin(variant);
  const max = edgesClueMax(variant);
  const slots = edgesClueSlots(variant);
  for (let i = 0; i < 9; i++) {
    const token = parts[i];
    if (!token || token === "." || token === "-") {
      clues.push(-1);
      continue;
    }
    if (start + i >= slots) throw new Error("This variant has no clues on that side.");
    if (!/^\d+$/.test(token)) throw new Error("Outside clues must be whole numbers or .");
    const value = Number(token);
    if (value < min || value > max) throw new Error(`Outside clues must be from ${min} to ${max}.`);
    clues.push(value);
  }
  return clues;
}

export function edgesStringToPuzzle(text, variant) {
  const raw = String(text || "").trim();
  if (!raw) throw new Error("Edges puzzle is empty.");
  const compact = raw.replace(/\s+/g, "");
  let inside = compact;
  let sides = null;
  if (compact.includes("|")) {
    const parts = compact.split("|");
    inside = parts[0];
    sides = parts.slice(1);
  }
  if (inside.length !== 81) throw new Error("The inside grid must be 81 characters.");
  const grid = new Uint8Array(81);
  for (let i = 0; i < 81; i++) {
    const ch = inside[i];
    if (ch === "." || ch === "0") continue;
    if (ch < "1" || ch > "9") throw new Error("Inside cells must be 1–9 or .");
    grid[i] = ch.charCodeAt(0) - 48;
  }
  const clues = new Int16Array(36);
  clues.fill(-1);
  if (!sides) return { grid, clues };
  if (sides.length !== 2 && sides.length !== 4) throw new Error("Outside clues must be left|top or left|top|right|bottom.");
  const parsed = [
    parseSide(sides[0], variant, 0),
    parseSide(sides[1], variant, 9),
    sides[2] != null ? parseSide(sides[2], variant, 18) : Array(9).fill(-1),
    sides[3] != null ? parseSide(sides[3], variant, 27) : Array(9).fill(-1),
  ];
  for (let side = 0; side < 4; side++) for (let i = 0; i < 9; i++) clues[side * 9 + i] = parsed[side][i];
  return { grid, clues };
}

export function edgesSolutionGrid(text) {
  const raw = String(text || "").replace(/\s+/g, "");
  if (raw.length !== 81 || raw.includes("|")) return null;
  const grid = new Uint8Array(81);
  for (let i = 0; i < 81; i++) {
    const ch = raw[i];
    if (ch < "1" || ch > "9") return null;
    grid[i] = ch.charCodeAt(0) - 48;
  }
  return grid;
}

function masksFrom(values, cand) {
  return values.map((value, index) => (value ? bit(value) : cand[index]));
}

function sandwichSupport(masks, clue) {
  if (!Number.isInteger(clue) || clue < 0 || clue > 35) return null;
  const support = new Array(9).fill(0);
  const memo = new Map();
  const visit = (p, used, phase, sum) => {
    if (sum > clue || (phase === 2 && sum !== clue) || phase > 2) return false;
    if (p === 9) return phase === 2 && sum === clue;
    const key = ((phase * 36 + sum) << 9) | used;
    if (memo.has(key)) return memo.get(key);
    let valid = false;
    for (const digit of digitsOf(masks[p] & ~used)) {
      const bread = digit === 1 || digit === 9;
      const nextPhase = phase + (bread ? 1 : 0);
      if (nextPhase > 2) continue;
      const nextSum = sum + (!bread && phase === 1 ? digit : 0);
      if (visit(p + 1, used | bit(digit), nextPhase, nextSum)) {
        support[p] |= bit(digit);
        valid = true;
      }
    }
    memo.set(key, valid);
    return valid;
  };
  return visit(0, 0, 0, 0) ? support : null;
}

function edgeSupport(masks, clue) {
  if (!Number.isInteger(clue) || clue < 1 || clue > 8) return null;
  const support = new Array(9).fill(0);
  const memo = new Map();
  const visit = (p, used, first) => {
    if (p === 9) return true;
    const key = (first * 10 + p) * 1024 + used;
    if (memo.has(key)) return memo.get(key);
    let valid = false;
    for (const digit of digitsOf(masks[p] & ~used)) {
      if (p === 8 && Math.abs(first - digit) !== clue) continue;
      if (p === 0 && !digitsOf(masks[8]).some((last) => Math.abs(digit - last) === clue)) continue;
      if (visit(p + 1, used | bit(digit), p === 0 ? digit : first)) {
        support[p] |= bit(digit);
        valid = true;
      }
    }
    memo.set(key, valid);
    return valid;
  };
  return visit(0, 0, 0) ? support : null;
}

function skyscraperSupport(masks, clue) {
  if (!Number.isInteger(clue) || clue < 1 || clue > 9) return null;
  const support = new Array(9).fill(0);
  const memo = new Map();
  const visit = (p, used, tallest, visible) => {
    if (visible > clue || visible + (9 - tallest) < clue) return false;
    if (p === 9) return visible === clue;
    const key = used * 100 + tallest * 10 + visible;
    if (memo.has(key)) return memo.get(key);
    let valid = false;
    for (const digit of digitsOf(masks[p] & ~used)) {
      if (visit(p + 1, used | bit(digit), Math.max(tallest, digit), visible + (digit > tallest ? 1 : 0))) {
        support[p] |= bit(digit);
        valid = true;
      }
    }
    memo.set(key, valid);
    return valid;
  };
  return visit(0, 0, 0, 0) ? support : null;
}

function xSumSupport(masks, clue) {
  if (!Number.isInteger(clue) || clue < 1 || clue > 45) return null;
  const support = new Array(9).fill(0);
  const memo = new Map();
  const visit = (p, used, first, sum) => {
    if (sum > clue || (p > 0 && p >= first && sum !== clue)) return false;
    if (p === 9) return true;
    const key = ((first * 46 + sum) << 10) | used;
    if (memo.has(key)) return memo.get(key);
    let valid = false;
    for (const digit of digitsOf(masks[p] & ~used)) {
      const length = p === 0 ? digit : first;
      if (visit(p + 1, used | bit(digit), length, sum + (p < length ? digit : 0))) {
        support[p] |= bit(digit);
        valid = true;
      }
    }
    memo.set(key, valid);
    return valid;
  };
  return visit(0, 0, 0, 0) ? support : null;
}

function sumBeforeNineSupport(masks, clue) {
  if (!Number.isInteger(clue) || clue < 0 || clue > 36) return null;
  const support = new Array(9).fill(0);
  const memo = new Map();
  const visit = (p, used, sum) => {
    const passed = Boolean(used & bit(9));
    if (sum > clue || (passed && sum !== clue)) return false;
    if (p === 9) return sum === clue;
    const key = (sum << 10) | used;
    if (memo.has(key)) return memo.get(key);
    let valid = false;
    for (const digit of digitsOf(masks[p] & ~used)) {
      if (visit(p + 1, used | bit(digit), sum + (!passed && digit !== 9 ? digit : 0))) {
        support[p] |= bit(digit);
        valid = true;
      }
    }
    memo.set(key, valid);
    return valid;
  };
  return visit(0, 0, 0) ? support : null;
}

export function edgesLineSupport(values, cand, cells, clue, variant) {
  const masks = cells.map((cell) => (values[cell] ? bit(values[cell]) : cand[cell]));
  if (variant === "sandwich") return sandwichSupport(masks, clue);
  if (variant === "edge-difference") return edgeSupport(masks, clue);
  if (variant === "skyscraper") return skyscraperSupport(masks, clue);
  if (variant === "x-sums") return xSumSupport(masks, clue);
  return sumBeforeNineSupport(masks, clue);
}

function cluesFit(values, clues, variant) {
  const slots = edgesClueSlots(variant);
  for (let index = 0; index < slots; index++) {
    if (clues[index] < 0) continue;
    const line = edgesClueCells(index).map((cell) => values[cell]);
    if (line.some((digit) => digit < 1 || digit > 9)) return false;
    if (edgesClueValue(variant, line) !== clues[index]) return false;
  }
  return true;
}

function sudokuFits(values) {
  for (const unit of UNITS) {
    const seen = new Set();
    for (const cell of unit) {
      const digit = values[cell];
      if (digit < 1 || digit > 9 || seen.has(digit)) return false;
      seen.add(digit);
    }
  }
  return true;
}

export function edgesSolutionFits(puzzle, solution, variant) {
  if (!solution || solution.length !== 81 || !sudokuFits(solution)) return false;
  for (let i = 0; i < 81; i++) if (puzzle.grid[i] && puzzle.grid[i] !== solution[i]) return false;
  return cluesFit(solution, puzzle.clues, variant);
}

export function countEdges(grid, clues, variant, limit = 2, shouldStop = null) {
  const val = new Uint8Array(81);
  const cand = new Uint16Array(81);
  for (let i = 0; i < 81; i++) {
    val[i] = grid[i] || 0;
    cand[i] = val[i] ? bit(val[i]) : ALL;
  }
  for (let i = 0; i < 81; i++) {
    if (!val[i]) continue;
    for (const peer of PEERS[i]) {
      if (val[peer] === val[i]) return { solutions: 0, solution: null, incomplete: false };
      cand[peer] &= ~bit(val[i]);
    }
  }

  let solutions = 0;
  let first = null;
  let incomplete = false;
  const slots = edgesClueSlots(variant);

  const assign = (cell, digit) => {
    const mask = bit(digit);
    if (!(cand[cell] & mask) || val[cell]) return false;
    val[cell] = digit;
    cand[cell] = mask;
    for (const peer of PEERS[cell]) {
      if (val[peer] === digit) return false;
      if (cand[peer] & mask) {
        cand[peer] &= ~mask;
        if (!cand[peer] && !val[peer]) return false;
      }
    }
    return true;
  };

  const propagate = () => {
    for (let guard = 0; guard < 200; guard++) {
      let changed = false;
      for (let cell = 0; cell < 81; cell++) {
        if (val[cell]) continue;
        if (!cand[cell]) return false;
        if (popcount(cand[cell]) === 1) {
          if (!assign(cell, digitsOf(cand[cell])[0])) return false;
          changed = true;
        }
      }
      for (const unit of UNITS) {
        for (let digit = 1; digit <= 9; digit++) {
          const mask = bit(digit);
          let spot = -1;
          let count = 0;
          let placed = false;
          for (const cell of unit) {
            if (val[cell] === digit) placed = true;
            else if (!val[cell] && cand[cell] & mask) {
              count++;
              spot = cell;
            }
          }
          if (placed) continue;
          if (!count) return false;
          if (count === 1) {
            if (!assign(spot, digit)) return false;
            changed = true;
          }
        }
      }
      for (let index = 0; index < slots; index++) {
        if (clues[index] < 0) continue;
        const cells = edgesClueCells(index);
        const support = edgesLineSupport(val, cand, cells, clues[index], variant);
        if (!support) return false;
        for (let j = 0; j < 9; j++) {
          const cell = cells[j];
          if (val[cell]) {
            if (!(support[j] & bit(val[cell]))) return false;
            continue;
          }
          const next = cand[cell] & support[j];
          if (!next) return false;
          if (next !== cand[cell]) {
            cand[cell] = next;
            changed = true;
          }
        }
      }
      if (!changed) return true;
    }
    return true;
  };

  const dfs = () => {
    if (solutions >= limit || incomplete) return;
    if (shouldStop && shouldStop()) {
      incomplete = true;
      return;
    }
    const savedVal = val.slice();
    const savedCand = cand.slice();
    if (!propagate()) {
      val.set(savedVal);
      cand.set(savedCand);
      return;
    }
    let best = -1;
    let bestCount = 10;
    for (let cell = 0; cell < 81; cell++) {
      if (val[cell]) continue;
      const count = popcount(cand[cell]);
      if (count < bestCount) {
        bestCount = count;
        best = cell;
        if (count === 1) break;
      }
    }
    if (best < 0) {
      if (sudokuFits(val) && cluesFit(val, clues, variant)) {
        solutions++;
        if (!first) first = val.slice();
      }
      val.set(savedVal);
      cand.set(savedCand);
      return;
    }
    const choices = digitsOf(cand[best]);
    const branchVal = val.slice();
    const branchCand = cand.slice();
    for (const digit of choices) {
      val.set(branchVal);
      cand.set(branchCand);
      if (assign(best, digit)) dfs();
      if (solutions >= limit || incomplete) break;
    }
    val.set(savedVal);
    cand.set(savedCand);
  };

  dfs();
  return { solutions, solution: first, incomplete };
}

export function solveEdges(puzzle, variant) {
  const found = countEdges(puzzle.grid, puzzle.clues, variant, 1);
  return found.solution;
}

export function verifyEdges(puzzle, variant) {
  const inside = edgesInsideCount(puzzle.grid);
  const outside = edgesOutsideCount(puzzle.clues, variant);
  const found = countEdges(puzzle.grid, puzzle.clues, variant, 2);
  return {
    ok: !found.incomplete && found.solutions === 1,
    complete: !found.incomplete,
    unique: found.solutions === 1 && !found.incomplete,
    solutions: found.solutions,
    clues: inside + outside,
    inside,
    outside,
    solution: found.solutions === 1 ? found.solution : found.solution,
  };
}

export function bruteEdges(grid, clues, variant, limit = 3) {
  const val = Uint8Array.from(grid);
  let solutions = 0;
  const dfs = (cell) => {
    if (solutions >= limit) return;
    while (cell < 81 && val[cell]) cell++;
    if (cell === 81) {
      if (sudokuFits(val) && cluesFit(val, clues, variant)) solutions++;
      return;
    }
    for (let digit = 1; digit <= 9; digit++) {
      let ok = true;
      for (const peer of PEERS[cell]) if (val[peer] === digit) ok = false;
      if (!ok) continue;
      val[cell] = digit;
      dfs(cell + 1);
      val[cell] = 0;
      if (solutions >= limit) return;
    }
  };
  for (let i = 0; i < 81; i++) {
    if (!val[i]) continue;
    for (const peer of PEERS[i]) if (val[peer] === val[i]) return 0;
  }
  dfs(0);
  return solutions;
}

function mulberry32(seed) {
  let state = seed >>> 0;
  return () => {
    state |= 0;
    state = (state + 0x6d2b79f5) | 0;
    let t = Math.imul(state ^ (state >>> 15), 1 | state);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function shuffle(items, rng) {
  for (let i = items.length - 1; i > 0; i--) {
    const j = Math.floor(rng() * (i + 1));
    const tmp = items[i];
    items[i] = items[j];
    items[j] = tmp;
  }
  return items;
}

function fillGrid(rng) {
  const grid = new Uint8Array(81);
  const place = (cell) => {
    if (cell === 81) return true;
    const digits = shuffle([1, 2, 3, 4, 5, 6, 7, 8, 9], rng);
    for (const digit of digits) {
      let ok = true;
      for (const peer of PEERS[cell]) if (grid[peer] === digit) ok = false;
      if (!ok) continue;
      grid[cell] = digit;
      if (place(cell + 1)) return true;
      grid[cell] = 0;
    }
    return false;
  };
  return place(0) ? grid : null;
}

function stillUnique(grid, clues, variant, shouldStop) {
  const found = countEdges(grid, clues, variant, 2, shouldStop);
  return !found.incomplete && found.solutions === 1;
}

function digEdges(grid, clues, variant, rng, shouldStop) {
  const items = [];
  for (let i = 0; i < 81; i++) if (grid[i]) items.push({ kind: "cell", index: i });
  const slots = edgesClueSlots(variant);
  for (let i = 0; i < slots; i++) if (clues[i] >= 0) items.push({ kind: "clue", index: i });
  shuffle(items, rng);
  for (const item of items) {
    if (shouldStop()) return;
    if (item.kind === "cell") {
      const old = grid[item.index];
      if (!old) continue;
      grid[item.index] = 0;
      if (!stillUnique(grid, clues, variant, shouldStop)) grid[item.index] = old;
    } else {
      const old = clues[item.index];
      if (old < 0) continue;
      clues[item.index] = -1;
      if (!stillUnique(grid, clues, variant, shouldStop)) clues[item.index] = old;
    }
  }
}

function reduceEdges(grid, clues, solution, variant, rng, shouldStop) {
  const slots = edgesClueSlots(variant);
  for (let attempt = 0; attempt < 24; attempt++) {
    if (shouldStop()) return;
    const kept = [];
    for (let i = 0; i < 81; i++) if (grid[i]) kept.push({ kind: "cell", index: i });
    for (let i = 0; i < slots; i++) if (clues[i] >= 0) kept.push({ kind: "clue", index: i });
    if (kept.length < 2) return;
    const a = kept[Math.floor(rng() * kept.length)];
    let b = kept[Math.floor(rng() * kept.length)];
    if (a.kind === b.kind && a.index === b.index) continue;
    const savedA = a.kind === "cell" ? grid[a.index] : clues[a.index];
    const savedB = b.kind === "cell" ? grid[b.index] : clues[b.index];
    if (a.kind === "cell") grid[a.index] = 0;
    else clues[a.index] = -1;
    if (b.kind === "cell") grid[b.index] = 0;
    else clues[b.index] = -1;
    const found = countEdges(grid, clues, variant, 2, shouldStop);
    if (found.incomplete) {
      if (a.kind === "cell") grid[a.index] = savedA;
      else clues[a.index] = savedA;
      if (b.kind === "cell") grid[b.index] = savedB;
      else clues[b.index] = savedB;
      return;
    }
    if (found.solutions === 1) continue;
    let rescued = false;
    const missing = [];
    for (let i = 0; i < 81; i++) if (!grid[i]) missing.push({ kind: "cell", index: i });
    for (let i = 0; i < slots; i++) if (clues[i] < 0) missing.push({ kind: "clue", index: i });
    shuffle(missing, rng);
    const allClues = edgesCluesFor(solution, variant);
    for (const item of missing.slice(0, 12)) {
      if (item.kind === "cell") grid[item.index] = solution[item.index];
      else clues[item.index] = allClues[item.index];
      if (stillUnique(grid, clues, variant, shouldStop)) {
        rescued = true;
        break;
      }
      if (item.kind === "cell") grid[item.index] = 0;
      else clues[item.index] = -1;
    }
    if (!rescued) {
      if (a.kind === "cell") grid[a.index] = savedA;
      else clues[a.index] = savedA;
      if (b.kind === "cell") grid[b.index] = savedB;
      else clues[b.index] = savedB;
    }
  }
}

function redigEdges(grid, clues, solution, variant, rng, shouldStop) {
  const slots = edgesClueSlots(variant);
  const allClues = edgesCluesFor(solution, variant);
  const missing = [];
  for (let i = 0; i < 81; i++) if (!grid[i]) missing.push({ kind: "cell", index: i });
  for (let i = 0; i < slots; i++) if (clues[i] < 0) missing.push({ kind: "clue", index: i });
  shuffle(missing, rng);
  const restore = Math.min(missing.length, 2 + Math.floor(rng() * 4));
  for (let i = 0; i < restore; i++) {
    const item = missing[i];
    if (item.kind === "cell") grid[item.index] = solution[item.index];
    else clues[item.index] = allClues[item.index];
  }
  digEdges(grid, clues, variant, rng, shouldStop);
}

export async function runEdgesSearch(options) {
  const { variant, seed, shouldStop, onPuzzle, seedSolution, seedPuzzle } = options;
  const rng = mulberry32(Number(BigInt(seed) & 0xffffffffn) || 1);
  let best = 81 + edgesClueSlots(variant) + 1;
  const publish = (grid, clues, solution) => {
    const check = verifyEdges({ grid, clues }, variant);
    if (!check.ok) return;
    const objective = edgesObjective(grid, clues, variant);
    if (objective > best) return;
    best = objective;
    onPuzzle({
      clues: objective,
      inside: edgesInsideCount(grid),
      outside: edgesOutsideCount(clues, variant),
      puzzle: edgesPuzzleToString({ grid, clues }),
      solution: edgesSolutionToString(solution),
    });
  };

  if (seedSolution && seedSolution.length === 81) {
    const solution = Uint8Array.from(seedSolution);
    const grid = seedPuzzle && seedPuzzle.grid ? Uint8Array.from(seedPuzzle.grid) : Uint8Array.from(solution);
    const clues = seedPuzzle && seedPuzzle.clues ? Int16Array.from(seedPuzzle.clues) : edgesCluesFor(solution, variant);
    if (!seedPuzzle) {
      for (let i = 0; i < 81; i++) grid[i] = solution[i];
    }
    if (!stillUnique(grid, clues, variant, shouldStop)) {
      for (let i = 0; i < 81; i++) grid[i] = solution[i];
      const fresh = edgesCluesFor(solution, variant);
      clues.set(fresh);
    }
    digEdges(grid, clues, variant, rng, shouldStop);
    reduceEdges(grid, clues, solution, variant, rng, shouldStop);
    publish(grid, clues, solution);
  }

  while (!shouldStop()) {
    const solution = seedSolution && seedSolution.length === 81 && rng() < 0.45 ? Uint8Array.from(seedSolution) : fillGrid(rng);
    if (!solution) continue;
    const grid = Uint8Array.from(solution);
    const clues = edgesCluesFor(solution, variant);
    digEdges(grid, clues, variant, rng, shouldStop);
    publish(grid, clues, solution);
    for (let round = 0; round < 4 && !shouldStop(); round++) {
      redigEdges(grid, clues, solution, variant, rng, shouldStop);
      reduceEdges(grid, clues, solution, variant, rng, shouldStop);
      publish(grid, clues, solution);
    }
    await new Promise((resolve) => setTimeout(resolve, 0));
  }
}
