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

const ALL = 0xffff;
const CELL_HOUSE = Array.from({ length: 256 }, () => [0, 0, 0]);
const PEER_LIST = PEERS.map((peers) => Uint8Array.from(peers));

for (let h = 0; h < HOUSES.length; h++) {
  for (const cell of HOUSES[h]) CELL_HOUSE[cell][h < 16 ? 0 : h < 32 ? 1 : 2] = h;
}

function popcnt(mask) {
  let n = 0;
  let x = mask & ALL;
  while (x) {
    n++;
    x &= x - 1;
  }
  return n;
}

function ctz(mask) {
  return 31 - Math.clz32(mask & -mask);
}

function createState() {
  return {
    val: new Uint8Array(256),
    cand: new Uint16Array(256),
    dirty: new Uint8Array(48),
    solved: 0,
  };
}

function markDirty(state, cell) {
  const houses = CELL_HOUSE[cell];
  state.dirty[houses[0]] = 1;
  state.dirty[houses[1]] = 1;
  state.dirty[houses[2]] = 1;
}

function assignCell(state, cell, digit) {
  if (state.val[cell]) return state.val[cell] === digit;
  const bit = 1 << (digit - 1);
  if ((state.cand[cell] & bit) === 0) return false;
  const queue = assignCell.queue;
  let qh = 0;
  let qt = 0;
  state.val[cell] = digit;
  state.cand[cell] = bit;
  state.solved++;
  queue[qt++] = cell;
  while (qh < qt) {
    const placed = queue[qh++];
    const placedBit = 1 << (state.val[placed] - 1);
    markDirty(state, placed);
    const peers = PEER_LIST[placed];
    for (let i = 0; i < peers.length; i++) {
      const peer = peers[i];
      const mask = state.cand[peer];
      if ((mask & placedBit) === 0) continue;
      const next = mask & ~placedBit & ALL;
      if (!next) return false;
      state.cand[peer] = next;
      markDirty(state, peer);
      if ((next & (next - 1)) === 0 && !state.val[peer]) {
        state.val[peer] = ctz(next) + 1;
        state.solved++;
        queue[qt++] = peer;
      }
    }
  }
  return true;
}
assignCell.queue = new Uint16Array(256);

function hiddenSingles(state, house) {
  const cells = HOUSES[house];
  let once = 0;
  let twice = 0;
  let placed = 0;
  for (let k = 0; k < 16; k++) {
    const cell = cells[k];
    const mask = state.cand[cell];
    if (state.val[cell]) placed |= mask;
    else {
      twice |= once & mask;
      once |= mask;
    }
  }
  if (((placed | once) & ALL) !== ALL) return false;
  let singles = once & ~twice & ~placed & ALL;
  while (singles) {
    const bit = singles & -singles;
    singles &= ~bit;
    const digit = ctz(bit) + 1;
    let found = -1;
    for (let k = 0; k < 16; k++) {
      const cell = cells[k];
      if (!state.val[cell] && state.cand[cell] & bit) {
        found = cell;
        break;
      }
    }
    if (found < 0) {
      let already = false;
      for (let k = 0; k < 16; k++) if (state.val[cells[k]] === digit) already = true;
      if (already) continue;
      return false;
    }
    if (!assignCell(state, found, digit)) return false;
  }
  return true;
}

function eliminateMask(state, cell, bits) {
  if (state.val[cell] || (state.cand[cell] & bits) === 0) return true;
  const next = state.cand[cell] & ~bits & ALL;
  if (!next) return false;
  state.cand[cell] = next;
  markDirty(state, cell);
  if ((next & (next - 1)) === 0) return assignCell(state, cell, ctz(next) + 1);
  return true;
}

function lockedCandidates(state) {
  let eliminated = false;
  for (let box = 0; box < 16; box++) {
    const baseRow = (box >> 2) * 4;
    const baseCol = (box & 3) * 4;
    const rowMask = [0, 0, 0, 0];
    const colMask = [0, 0, 0, 0];
    let placed = 0;
    for (let dr = 0; dr < 4; dr++) {
      for (let dc = 0; dc < 4; dc++) {
        const cell = (baseRow + dr) * 16 + baseCol + dc;
        if (state.val[cell]) placed |= state.cand[cell];
        else {
          rowMask[dr] |= state.cand[cell];
          colMask[dc] |= state.cand[cell];
        }
      }
    }
    let rowOnce = 0;
    let rowTwice = 0;
    let colOnce = 0;
    let colTwice = 0;
    for (let i = 0; i < 4; i++) {
      rowTwice |= rowOnce & rowMask[i];
      rowOnce |= rowMask[i];
      colTwice |= colOnce & colMask[i];
      colOnce |= colMask[i];
    }
    const rowUnique = rowOnce & ~rowTwice & ~placed & ALL;
    if (rowUnique) {
      for (let dr = 0; dr < 4; dr++) {
        const bits = rowUnique & rowMask[dr];
        if (!bits) continue;
        const row = baseRow + dr;
        for (let col = 0; col < 16; col++) {
          if (col >= baseCol && col < baseCol + 4) continue;
          const before = state.cand[row * 16 + col];
          if (!eliminateMask(state, row * 16 + col, bits)) return false;
          if (state.cand[row * 16 + col] !== before) eliminated = true;
        }
      }
    }
    const colUnique = colOnce & ~colTwice & ~placed & ALL;
    if (colUnique) {
      for (let dc = 0; dc < 4; dc++) {
        const bits = colUnique & colMask[dc];
        if (!bits) continue;
        const col = baseCol + dc;
        for (let row = 0; row < 16; row++) {
          if (row >= baseRow && row < baseRow + 4) continue;
          const before = state.cand[row * 16 + col];
          if (!eliminateMask(state, row * 16 + col, bits)) return false;
          if (state.cand[row * 16 + col] !== before) eliminated = true;
        }
      }
    }
  }
  if (eliminated || state.solved >= 160) return true;

  for (let row = 0; row < 16; row++) {
    const band = [0, 0, 0, 0];
    let placed = 0;
    for (let col = 0; col < 16; col++) {
      const cell = row * 16 + col;
      if (state.val[cell]) placed |= state.cand[cell];
      else band[col >> 2] |= state.cand[cell];
    }
    let once = 0;
    let twice = 0;
    for (let slot = 0; slot < 4; slot++) {
      twice |= once & band[slot];
      once |= band[slot];
    }
    const unique = once & ~twice & ~placed & ALL;
    if (!unique) continue;
    for (let slot = 0; slot < 4; slot++) {
      const bits = unique & band[slot];
      if (!bits) continue;
      const baseRow = (row >> 2) * 4;
      const baseCol = slot * 4;
      for (let dr = 0; dr < 4; dr++) {
        if (baseRow + dr === row) continue;
        for (let dc = 0; dc < 4; dc++) {
          if (!eliminateMask(state, (baseRow + dr) * 16 + baseCol + dc, bits)) return false;
        }
      }
    }
  }
  for (let col = 0; col < 16; col++) {
    const stack = [0, 0, 0, 0];
    let placed = 0;
    for (let row = 0; row < 16; row++) {
      const cell = row * 16 + col;
      if (state.val[cell]) placed |= state.cand[cell];
      else stack[row >> 2] |= state.cand[cell];
    }
    let once = 0;
    let twice = 0;
    for (let slot = 0; slot < 4; slot++) {
      twice |= once & stack[slot];
      once |= stack[slot];
    }
    const unique = once & ~twice & ~placed & ALL;
    if (!unique) continue;
    for (let slot = 0; slot < 4; slot++) {
      const bits = unique & stack[slot];
      if (!bits) continue;
      const baseRow = slot * 4;
      const baseCol = (col >> 2) * 4;
      for (let dc = 0; dc < 4; dc++) {
        if (baseCol + dc === col) continue;
        for (let dr = 0; dr < 4; dr++) {
          if (!eliminateMask(state, (baseRow + dr) * 16 + baseCol + dc, bits)) return false;
        }
      }
    }
  }
  return true;
}

function nakedSubsets(state, size) {
  for (let house = 0; house < 48; house++) {
    const cells = HOUSES[house];
    const blanks = [];
    for (let k = 0; k < 16; k++) if (!state.val[cells[k]]) blanks.push(cells[k]);
    const chosen = [];
    const walk = (start) => {
      if (chosen.length === size) {
        let union = 0;
        for (const cell of chosen) union |= state.cand[cell];
        if (popcnt(union) !== size) return true;
        for (const cell of chosen) {
          const count = popcnt(state.cand[cell]);
          if (count < 2 || count > size) return true;
        }
        for (let k = 0; k < 16; k++) {
          const cell = cells[k];
          if (state.val[cell] || chosen.includes(cell)) continue;
          if (!eliminateMask(state, cell, union)) return false;
        }
        return true;
      }
      for (let i = start; i < blanks.length; i++) {
        chosen.push(blanks[i]);
        if (!walk(i + 1)) return false;
        chosen.pop();
      }
      return true;
    };
    if (!walk(0)) return false;
  }
  return true;
}

function hiddenSubsets(state, size) {
  for (let house = 0; house < 48; house++) {
    const cells = HOUSES[house];
    const digits = [];
    for (let digit = 1; digit <= 16; digit++) {
      let placed = false;
      for (let k = 0; k < 16; k++) {
        if (state.val[cells[k]] === digit) placed = true;
      }
      if (!placed) digits.push(digit);
    }
    const chosen = [];
    const walk = (start) => {
      if (chosen.length === size) {
        let mask = 0;
        for (const digit of chosen) mask |= 1 << (digit - 1);
        let placed = 0;
        const places = [];
        for (let k = 0; k < 16; k++) {
          const cell = cells[k];
          if (state.val[cell]) placed |= state.cand[cell];
          else if (state.cand[cell] & mask) places.push(cell);
        }
        if (placed & mask) return true;
        if (places.length !== size) return true;
        let covered = 0;
        for (const cell of places) covered |= state.cand[cell];
        if ((covered & mask) !== mask) return true;
        const drop = ~mask & ALL;
        for (const cell of places) {
          if (!eliminateMask(state, cell, drop)) return false;
        }
        return true;
      }
      for (let i = start; i < digits.length; i++) {
        chosen.push(digits[i]);
        if (!walk(i + 1)) return false;
        chosen.pop();
      }
      return true;
    };
    if (!walk(0)) return false;
  }
  return true;
}

function propagate(state) {
  for (let guard = 0; guard < 4096; guard++) {
    let any = false;
    for (let house = 0; house < 48; house++) {
      if (!state.dirty[house]) continue;
      state.dirty[house] = 0;
      any = true;
      if (!hiddenSingles(state, house)) return false;
    }
    if (any) continue;
    if (!lockedCandidates(state)) return false;
    let dirty = false;
    for (let house = 0; house < 48; house++) if (state.dirty[house]) dirty = true;
    if (dirty) continue;
    if (!nakedSubsets(state, 2) || !hiddenSubsets(state, 2)) return false;
    dirty = false;
    for (let house = 0; house < 48; house++) if (state.dirty[house]) dirty = true;
    if (dirty) continue;
    if (!nakedSubsets(state, 3) || !hiddenSubsets(state, 3)) return false;
    dirty = false;
    for (let house = 0; house < 48; house++) if (state.dirty[house]) dirty = true;
    if (!dirty) return true;
  }
  return false;
}

function loadPuzzle(puzzle) {
  const state = createState();
  state.cand.fill(ALL);
  for (let i = 0; i < 256; i++) {
    const digit = puzzle[i];
    if (!digit) continue;
    if (digit > 16 || !assignCell(state, i, digit)) return null;
  }
  state.dirty.fill(1);
  return state;
}

function chooseBranch(state) {
  let bestCell = -1;
  let bestCount = 17;
  for (let i = 0; i < 256; i++) {
    if (state.val[i]) continue;
    const count = popcnt(state.cand[i]);
    if (count < bestCount) {
      bestCount = count;
      bestCell = i;
      if (count <= 2) break;
    }
  }
  if (bestCount <= 2) return { kind: "cell", cell: bestCell, count: bestCount };
  let bestHouse = -1;
  let bestDigit = 0;
  for (let house = 0; house < 48; house++) {
    const cells = HOUSES[house];
    const counts = new Uint8Array(16);
    let placed = 0;
    for (let k = 0; k < 16; k++) {
      const cell = cells[k];
      if (state.val[cell]) placed |= state.cand[cell];
      else {
        let mask = state.cand[cell];
        while (mask) {
          const bit = mask & -mask;
          counts[ctz(bit)]++;
          mask &= mask - 1;
        }
      }
    }
    for (let digit = 0; digit < 16; digit++) {
      if (placed & (1 << digit)) continue;
      if (counts[digit] > 0 && counts[digit] < bestCount) {
        bestCount = counts[digit];
        bestHouse = house;
        bestDigit = digit + 1;
        if (bestCount <= 2) return { kind: "house", house: bestHouse, digit: bestDigit, count: bestCount };
      }
    }
  }
  if (bestHouse >= 0) return { kind: "house", house: bestHouse, digit: bestDigit, count: bestCount };
  return { kind: "cell", cell: bestCell, count: bestCount };
}

function cloneState(state) {
  return {
    val: state.val.slice(),
    cand: state.cand.slice(),
    dirty: state.dirty.slice(),
    solved: state.solved,
  };
}

function search(state, limit, found) {
  if (found.length >= limit) return;
  if (!propagate(state)) return;
  if (state.solved === 256) {
    found.push(state.val.slice());
    return;
  }
  const branch = chooseBranch(state);
  if (branch.kind === "cell") {
    let mask = state.cand[branch.cell];
    while (mask && found.length < limit) {
      const bit = mask & -mask;
      mask &= ~bit;
      const next = cloneState(state);
      if (assignCell(next, branch.cell, ctz(bit) + 1)) search(next, limit, found);
    }
    return;
  }
  const cells = HOUSES[branch.house];
  const bit = 1 << (branch.digit - 1);
  for (let k = 0; k < 16 && found.length < limit; k++) {
    const cell = cells[k];
    if (state.val[cell] || (state.cand[cell] & bit) === 0) continue;
    const next = cloneState(state);
    if (assignCell(next, cell, branch.digit)) search(next, limit, found);
  }
}

function collectSolutions(puzzle, limit) {
  const state = loadPuzzle(puzzle);
  if (!state) return [];
  const found = [];
  search(state, limit, found);
  return found;
}

export function solveClassic16(puzzle) {
  const found = collectSolutions(puzzle, 1);
  const solution = found[0] || null;
  if (!solution || !classic16SolutionFits(puzzle, solution)) return null;
  return solution;
}

export function verifyClassic16(puzzle) {
  const clues = classic16ClueCount(puzzle);
  const found = collectSolutions(puzzle, 2);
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
