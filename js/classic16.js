// Classic 16x16 Sudoku: values 1..16, 4x4 boxes, 256 cells.

export const CLASSIC16_SIZE = 256;

const HOUSES = [];
const PEERS = Array.from({ length: 256 }, () => []);

for (let r = 0; r < 16; r++) HOUSES.push(Array.from({ length: 16 }, (_, c) => r * 16 + c));
for (let c = 0; c < 16; c++) HOUSES.push(Array.from({ length: 16 }, (_, r) => r * 16 + c));
for (let br = 0; br < 4; br++) {
  for (let bc = 0; bc < 4; bc++) {
    const box = [];
    for (let r = 0; r < 4; r++) for (let c = 0; c < 4; c++) box.push((br * 4 + r) * 16 + bc * 4 + c);
    HOUSES.push(box);
  }
}
for (const house of HOUSES) {
  for (const a of house) {
    for (const b of house) {
      if (a !== b && !PEERS[a].includes(b)) PEERS[a].push(b);
    }
  }
}

export function classic16ClueCount(puzzle) {
  let n = 0;
  for (let i = 0; i < 256; i++) if (puzzle[i]) n++;
  return n;
}

function tokenOf(value) {
  return value ? String(value) : ".";
}

export function classic16PuzzleToString(puzzle) {
  const rows = [];
  for (let r = 0; r < 16; r++) {
    const tokens = [];
    for (let c = 0; c < 16; c++) tokens.push(tokenOf(puzzle[r * 16 + c]));
    rows.push(tokens.join(" "));
  }
  return rows.join("\n");
}

function compactValue(ch) {
  if (ch === "." || ch === "0") return 0;
  if (ch >= "1" && ch <= "9") return ch.charCodeAt(0) - 48;
  const up = ch.toUpperCase();
  if (up >= "A" && up <= "G") return up.charCodeAt(0) - 55;
  return -1;
}

export function classic16StringToPuzzle(text) {
  const raw = String(text || "").trim();
  if (!raw) throw new Error("Classic 16×16 grid is empty");
  const compact = raw.replace(/\s+/g, "");
  if (compact.length === 256 && !/[,]|[0-9]{2}/.test(raw) && /^[0-9A-Ga-g.]+$/.test(compact)) {
    const puzzle = new Uint8Array(256);
    for (let i = 0; i < 256; i++) {
      const value = compactValue(compact[i]);
      if (value < 0) throw new Error("Invalid Classic 16×16 character");
      puzzle[i] = value;
    }
    return puzzle;
  }
  const tokens = raw.split(/[\s,]+/).filter(Boolean);
  if (tokens.length !== 256) throw new Error("Classic 16×16 grid must have 256 tokens");
  const puzzle = new Uint8Array(256);
  for (let i = 0; i < 256; i++) {
    const token = tokens[i];
    if (token === "." || token === "0") continue;
    if (!/^\d{1,2}$/.test(token)) throw new Error("Invalid Classic 16×16 token");
    const value = Number(token);
    if (value < 1 || value > 16) throw new Error("Classic 16×16 values must be 1 to 16");
    puzzle[i] = value;
  }
  return puzzle;
}

export function classic16SolutionFits(puzzle, solution) {
  for (const house of HOUSES) {
    let seen = 0;
    for (const cell of house) {
      const digit = solution[cell];
      if (digit < 1 || digit > 16) return false;
      const bit = 1 << (digit - 1);
      if (seen & bit) return false;
      seen |= bit;
    }
  }
  for (let i = 0; i < 256; i++) {
    if (puzzle[i] && puzzle[i] !== solution[i]) return false;
  }
  return true;
}

function candidates(values, index) {
  let mask = 0xffff;
  for (const peer of PEERS[index]) {
    if (values[peer]) mask &= ~(1 << (values[peer] - 1));
  }
  return mask & 0xffff;
}

function popcnt(mask) {
  let n = 0;
  let x = mask & 0xffff;
  while (x) {
    n++;
    x &= x - 1;
  }
  return n;
}

function propagate(values, cand) {
  let changed = true;
  while (changed) {
    changed = false;
    for (let i = 0; i < 256; i++) {
      if (values[i]) continue;
      const mask = cand[i] & candidates(values, i);
      if (!mask) return false;
      if (mask !== cand[i]) {
        cand[i] = mask;
        changed = true;
      }
      if (popcnt(mask) === 1) {
        values[i] = 32 - Math.clz32(mask);
        cand[i] = mask;
        changed = true;
      }
    }
    for (const house of HOUSES) {
      for (let digit = 1; digit <= 16; digit++) {
        const bit = 1 << (digit - 1);
        let place = -1;
        let count = 0;
        let present = false;
        for (const cell of house) {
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
        if (!count) return false;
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
  if (!propagate(values, cand)) return;
  let best = -1;
  let bestMask = 0;
  let bestCount = 17;
  for (let i = 0; i < 256; i++) {
    if (values[i]) continue;
    const count = popcnt(cand[i]);
    if (count < bestCount) {
      best = i;
      bestMask = cand[i];
      bestCount = count;
      if (count === 2) break;
    }
  }
  if (best < 0) {
    found.push(values.slice());
    return;
  }
  for (let digit = 1; digit <= 16 && found.length < limit; digit++) {
    if ((bestMask & (1 << (digit - 1))) === 0) continue;
    const nextValues = values.slice();
    const nextCand = cand.slice();
    nextValues[best] = digit;
    nextCand[best] = 1 << (digit - 1);
    search(nextValues, nextCand, limit, found);
  }
}

function startCand(values) {
  const cand = new Uint16Array(256);
  cand.fill(0xffff);
  for (let i = 0; i < 256; i++) if (values[i]) cand[i] = 1 << (values[i] - 1);
  return cand;
}

function startValues(puzzle) {
  const values = Uint8Array.from(puzzle);
  for (let i = 0; i < 256; i++) {
    if (!values[i]) continue;
    if (values[i] > 16) return null;
    for (const peer of PEERS[i]) {
      if (values[peer] === values[i]) return null;
    }
  }
  return values;
}

export function solveClassic16(puzzle) {
  const values = startValues(puzzle);
  if (!values) return null;
  const found = [];
  search(values, startCand(values), 1, found);
  const solution = found[0] || null;
  if (!solution || !classic16SolutionFits(puzzle, solution)) return null;
  return solution;
}

export function verifyClassic16(puzzle) {
  const clues = classic16ClueCount(puzzle);
  const values = startValues(puzzle);
  if (!values) {
    return { clues, solutions: 0, unique: false, complete: true, solution: null, ok: false };
  }
  const found = [];
  search(values, startCand(values), 2, found);
  const solution = found.length === 1 ? found[0] : null;
  const ok = Boolean(solution && classic16SolutionFits(puzzle, solution));
  return {
    clues,
    solutions: found.length,
    unique: found.length === 1,
    complete: true,
    solution: ok ? solution : null,
    ok,
  };
}
