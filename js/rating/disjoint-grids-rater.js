// Walkthrough rating for 9x9 Disjoint Grids Sudoku, matching nahiphog/DisjointGridsSudoku.
function rateDisjointGrids(puzzleText, solutionText) {
  const puzzle = Array.from(String(puzzleText || ""), (ch) => (ch >= "1" && ch <= "9" ? Number(ch) : 0));
  const solution = Array.from(String(solutionText || ""), (ch) => (ch >= "1" && ch <= "9" ? Number(ch) : 0));
  const ALL = 0b111111111;
  const bits = (mask) => {
    const out = [];
    for (let d = 1; d <= 9; d++) if (mask & (1 << (d - 1))) out.push(d);
    return out;
  };
  const count = (mask) => bits(mask).length;
  const box = (r, c) => Math.floor(r / 3) * 3 + Math.floor(c / 3);
  const cellIndex = (row, column) => row * 9 + column;
  const bitFor = (digit) => 1 << (digit - 1);
  const maskOf = (options) => options.reduce((mask, digit) => mask | bitFor(digit), 0);
  const seesCell = (first, second) =>
    first !== second &&
    (Math.floor(first / 9) === Math.floor(second / 9) ||
      first % 9 === second % 9 ||
      box(Math.floor(first / 9), first % 9) === box(Math.floor(second / 9), second % 9));
  const choose = (items, size) => {
    const result = [];
    const visit = (from, chosen) => {
      if (chosen.length === size) {
        result.push([...chosen]);
        return;
      }
      for (let index = from; index <= items.length - (size - chosen.length); index++) {
        chosen.push(items[index]);
        visit(index + 1, chosen);
        chosen.pop();
      }
    };
    visit(0, []);
    return result;
  };
  const unitCells = [
    ...Array.from({ length: 9 }, (_, row) => Array.from({ length: 9 }, (_, column) => [row, column])),
    ...Array.from({ length: 9 }, (_, column) => Array.from({ length: 9 }, (_, row) => [row, column])),
    ...Array.from({ length: 9 }, (_, boxIndex) => {
      const rowStart = Math.floor(boxIndex / 3) * 3;
      const columnStart = (boxIndex % 3) * 3;
      return Array.from({ length: 9 }, (_, index) => [rowStart + Math.floor(index / 3), columnStart + (index % 3)]);
    }),
  ];
  const replay = [
    Array.from({ length: 9 }, (_, r) => Array.from({ length: 9 }, (_, c) => puzzle[r * 9 + c] || 0)),
    Array.from({ length: 9 }, (_, r) => Array.from({ length: 9 }, (_, c) => puzzle[81 + r * 9 + c] || 0)),
  ];
  const solved = [
    Array.from({ length: 9 }, (_, r) => Array.from({ length: 9 }, (_, c) => solution[r * 9 + c] || 0)),
    Array.from({ length: 9 }, (_, r) => Array.from({ length: 9 }, (_, c) => solution[81 + r * 9 + c] || 0)),
  ];
  const masks = (grid) => {
    const rows = Array(9).fill(0);
    const cols = Array(9).fill(0);
    const boxes = Array(9).fill(0);
    for (let r = 0; r < 9; r++) {
      for (let c = 0; c < 9; c++) {
        const d = grid[r][c];
        if (d) {
          const b = 1 << (d - 1);
          rows[r] |= b;
          cols[c] |= b;
          boxes[box(r, c)] |= b;
        }
      }
    }
    return { rows, cols, boxes };
  };
  const candidates = (side, r, c) => {
    const own = replay[side];
    const other = replay[side ? 0 : 1];
    if (own[r][c]) return [];
    const m = masks(own);
    let used = m.rows[r] | m.cols[c] | m.boxes[box(r, c)];
    if (other[r][c]) used |= 1 << (other[r][c] - 1);
    return bits(ALL & ~used);
  };
  const preferSide = (items, preferred) =>
    [...items].sort((a, b) => (a.side === preferred ? -1 : 1) - (b.side === preferred ? -1 : 1) || a.row - b.row || a.column - b.column)[0];
  const findLogicalPlacement = (open, preferred) => {
    const byCell = new Map(open.map((item) => [item.side + "-" + item.row + "-" + item.column, item]));
    const fullHouses = [];
    for (const side of [0, 1]) {
      for (const unit of unitCells) {
        const empties = unit.map(([row, column]) => byCell.get(side + "-" + row + "-" + column)).filter(Boolean);
        if (empties.length === 1 && empties[0].options.length === 1) {
          fullHouses.push({ ...empties[0], digit: empties[0].options[0], technique: "Full House" });
        }
      }
    }
    if (fullHouses.length) return preferSide(fullHouses, preferred);
    const naked = open.filter((item) => item.options.length === 1).map((item) => ({ ...item, digit: item.options[0], technique: "Naked Single" }));
    if (naked.length) return preferSide(naked, preferred);
    const hidden = [];
    for (const side of [0, 1]) {
      for (const unit of unitCells) {
        for (let digit = 1; digit <= 9; digit++) {
          const matches = unit
            .map(([row, column]) => byCell.get(side + "-" + row + "-" + column))
            .filter((item) => item !== undefined)
            .filter((item) => item.options.includes(digit));
          if (matches.length === 1) hidden.push({ ...matches[0], digit, technique: "Hidden Single" });
        }
      }
    }
    return hidden.length ? preferSide(hidden, preferred) : null;
  };
  const makeElimination = (technique, side, removed) => (removed.length ? { technique, side, removed } : null);
  const findLocked = (states) => {
    for (const side of [0, 1]) {
      for (let digit = 1; digit <= 9; digit++) {
        const bit = bitFor(digit);
        for (let boxIndex = 0; boxIndex < 9; boxIndex++) {
          const candidatesInBox = unitCells[18 + boxIndex].filter(([row, column]) => states[side][cellIndex(row, column)] & bit);
          if (candidatesInBox.length < 2) continue;
          const sameRow = candidatesInBox.every(([row]) => row === candidatesInBox[0][0]);
          const sameColumn = candidatesInBox.every(([, column]) => column === candidatesInBox[0][1]);
          if (!sameRow && !sameColumn) continue;
          const line = sameRow ? unitCells[candidatesInBox[0][0]] : unitCells[9 + candidatesInBox[0][1]];
          const removed = [];
          for (const [row, column] of line) {
            if (box(row, column) !== boxIndex && states[side][cellIndex(row, column)] & bit) removed.push({ side, row, column, digit });
          }
          const action = makeElimination("Locked Candidates", side, removed);
          if (action) return action;
        }
        for (let lineIndex = 0; lineIndex < 18; lineIndex++) {
          const candidatesInLine = unitCells[lineIndex].filter(([row, column]) => states[side][cellIndex(row, column)] & bit);
          if (candidatesInLine.length < 2 || !candidatesInLine.every(([row, column]) => box(row, column) === box(candidatesInLine[0][0], candidatesInLine[0][1]))) continue;
          const boxIndex = box(candidatesInLine[0][0], candidatesInLine[0][1]);
          const removed = [];
          for (const [row, column] of unitCells[18 + boxIndex]) {
            if (!unitCells[lineIndex].some(([r, c]) => r === row && c === column) && states[side][cellIndex(row, column)] & bit) {
              removed.push({ side, row, column, digit });
            }
          }
          const action = makeElimination("Locked Candidates", side, removed);
          if (action) return action;
        }
      }
    }
    return null;
  };
  const findSubset = (states, hidden, size) => {
    const tail = size === 2 ? "Pair" : size === 3 ? "Triple" : "Quadruple";
    const technique = (hidden ? "Hidden " : "Naked ") + tail;
    for (const side of [0, 1]) {
      for (const unit of unitCells) {
        const cells = unit.map(([row, column]) => ({ row, column, mask: states[side][cellIndex(row, column)] })).filter((cell) => cell.mask);
        if (hidden) {
          for (const digitsToKeep of choose([1, 2, 3, 4, 5, 6, 7, 8, 9], size)) {
            const keep = digitsToKeep.reduce((mask, digit) => mask | bitFor(digit), 0);
            if (!digitsToKeep.every((digit) => cells.some((cell) => cell.mask & bitFor(digit)))) continue;
            const selected = cells.filter((cell) => cell.mask & keep);
            if (selected.length !== size) continue;
            const removed = [];
            for (const cell of selected) for (const digit of bits(cell.mask & ~keep)) removed.push({ side, row: cell.row, column: cell.column, digit });
            const action = makeElimination(technique, side, removed);
            if (action) return action;
          }
        } else {
          for (const selected of choose(cells.filter((cell) => count(cell.mask) <= size), size)) {
            const keep = selected.reduce((mask, cell) => mask | cell.mask, 0);
            if (count(keep) !== size) continue;
            const removed = [];
            for (const cell of cells) {
              if (!selected.includes(cell)) for (const digit of bits(cell.mask & keep)) removed.push({ side, row: cell.row, column: cell.column, digit });
            }
            const action = makeElimination(technique, side, removed);
            if (action) return action;
          }
        }
      }
    }
    return null;
  };
  const findRemotePairs = (states) => {
    for (const side of [0, 1]) {
      const masks = states[side];
      const groups = new Map();
      masks.forEach((mask, cell) => {
        if (count(mask) === 2) {
          const cells = groups.get(mask) || [];
          cells.push(cell);
          groups.set(mask, cells);
        }
      });
      for (const [mask, cells] of groups) {
        const colors = new Map();
        for (const start of cells) {
          if (colors.has(start)) continue;
          const queue = [start];
          const component = [];
          colors.set(start, 0);
          let valid = true;
          for (let i = 0; i < queue.length; i++) {
            const cell = queue[i];
            component.push(cell);
            for (const next of cells) {
              if (!seesCell(cell, next)) continue;
              if (!colors.has(next)) {
                colors.set(next, 1 - colors.get(cell));
                queue.push(next);
              } else if (colors.get(next) === colors.get(cell)) valid = false;
            }
          }
          if (!valid || component.length < 4) continue;
          const removed = [];
          masks.forEach((candidate, cell) => {
            if (component.includes(cell) || !(candidate & mask)) return;
            if (![0, 1].every((color) => component.some((peer) => colors.get(peer) === color && seesCell(cell, peer)))) return;
            for (const digit of bits(candidate & mask)) removed.push({ side, row: Math.floor(cell / 9), column: cell % 9, digit });
          });
          const action = makeElimination("Remote Pairs", side, removed);
          if (action) return action;
        }
      }
    }
    return null;
  };
  const findXWing = (states) => {
    for (const side of [0, 1]) {
      for (const transpose of [false, true]) {
        for (let digit = 1; digit <= 9; digit++) {
          const bit = bitFor(digit);
          for (const lines of choose([0, 1, 2, 3, 4, 5, 6, 7, 8], 2)) {
            const targets = lines.map((line) => [0, 1, 2, 3, 4, 5, 6, 7, 8].filter((target) => states[side][cellIndex(transpose ? target : line, transpose ? line : target)] & bit));
            if (targets[0].length !== 2 || targets[0].join() !== targets[1].join()) continue;
            const removed = [];
            for (const target of targets[0]) {
              for (let line = 0; line < 9; line++) {
                if (lines.includes(line)) continue;
                const row = transpose ? target : line;
                const column = transpose ? line : target;
                if (states[side][cellIndex(row, column)] & bit) removed.push({ side, row, column, digit });
              }
            }
            const action = makeElimination("X-Wing", side, removed);
            if (action) return action;
          }
        }
      }
    }
    return null;
  };
  const findWing = (states, technique) => {
    for (const side of [0, 1]) {
      const masks = states[side];
      const bivalue = [0, 1, 2, 3, 4, 5, 6, 7, 8].flatMap((row) => [0, 1, 2, 3, 4, 5, 6, 7, 8].map((column) => cellIndex(row, column))).filter((cell) => count(masks[cell]) === 2);
      const removals = (digit, required, excluded) =>
        bivalue
          .concat(Array.from({ length: 81 }, (_, cell) => cell))
          .filter((cell, index, all) => all.indexOf(cell) === index && !excluded.includes(cell) && masks[cell] & bitFor(digit) && required.every((other) => seesCell(cell, other)))
          .map((cell) => ({ side, row: Math.floor(cell / 9), column: cell % 9, digit }));
      if (technique === "XY-Wing") {
        for (const pivot of bivalue) {
          const [x, y] = bits(masks[pivot]);
          const wings = bivalue.filter((cell) => seesCell(cell, pivot));
          for (const first of wings) {
            for (const second of wings) {
              if (first === second || !(masks[first] & bitFor(x))) continue;
              const z = bits(masks[first]).find((digit) => digit !== x);
              if (!z || z === y || masks[second] !== (bitFor(y) | bitFor(z))) continue;
              const action = makeElimination(technique, side, removals(z, [first, second], [pivot, first, second]));
              if (action) return action;
            }
          }
        }
      }
      if (technique === "XYZ-Wing") {
        for (let pivot = 0; pivot < 81; pivot++) {
          if (count(masks[pivot]) !== 3) continue;
          const wings = bivalue.filter((cell) => seesCell(cell, pivot) && (masks[cell] & masks[pivot]) === masks[cell]);
          for (const [first, second] of choose(wings, 2)) {
            const shared = masks[first] & masks[second];
            if (count(shared) !== 1 || (masks[first] | masks[second]) !== masks[pivot]) continue;
            const z = bits(shared)[0];
            const action = makeElimination(technique, side, removals(z, [pivot, first, second], [pivot, first, second]));
            if (action) return action;
          }
        }
      }
      if (technique === "W-Wing") {
        for (const [first, second] of choose(bivalue, 2)) {
          if (masks[first] !== masks[second] || seesCell(first, second)) continue;
          const [x, y] = bits(masks[first]);
          for (const [link, eliminated] of [[x, y], [y, x]]) {
            for (const unit of unitCells) {
              const endpoints = unit.map(([row, column]) => cellIndex(row, column)).filter((cell) => masks[cell] & bitFor(link));
              if (endpoints.length !== 2 || endpoints.includes(first) || endpoints.includes(second)) continue;
              if (!((seesCell(endpoints[0], first) && seesCell(endpoints[1], second)) || (seesCell(endpoints[1], first) && seesCell(endpoints[0], second)))) continue;
              const action = makeElimination(technique, side, removals(eliminated, [first, second], [first, second, ...endpoints]));
              if (action) return action;
            }
          }
        }
      }
    }
    return null;
  };
  const ring = Array.from({ length: 81 }, (_, index) => index).filter((index) => {
    const row = Math.floor(index / 9);
    const column = index % 9;
    return row >= 2 && row <= 6 && column >= 2 && column <= 6 && (row === 2 || row === 6 || column === 2 || column === 6);
  });
  const corners = [0, 1, 7, 8].flatMap((row) => [0, 1, 7, 8].map((column) => row * 9 + column));
  const findPhistomefelRing = (states) => {
    for (const side of [0, 1]) {
      const values = replay[side].flat();
      for (let digit = 1; digit <= 9; digit++) {
        const bit = 1 << (digit - 1);
        const bounds = (cells) => {
          const placed = cells.filter((cell) => values[cell] === digit).length;
          const possible = cells.filter((cell) => !values[cell] && states[side][cell] & bit);
          return { placed, possible, maximum: placed + possible.length };
        };
        const ringBounds = bounds(ring);
        const cornerBounds = bounds(corners);
        for (const [target, other] of [[ringBounds, cornerBounds], [cornerBounds, ringBounds]]) {
          const removed = [];
          if (target.placed === other.maximum) {
            for (const cell of target.possible) removed.push({ side, row: Math.floor(cell / 9), column: cell % 9, digit });
          } else if (target.maximum === other.placed) {
            for (const cell of target.possible) {
              for (let candidate = 1; candidate <= 9; candidate++) {
                if (candidate !== digit && states[side][cell] & (1 << (candidate - 1))) {
                  removed.push({ side, row: Math.floor(cell / 9), column: cell % 9, digit: candidate });
                }
              }
            }
          } else continue;
          const action = makeElimination("Phistomefel Ring", side, removed);
          if (action) return action;
        }
      }
    }
    return null;
  };

  const steps = [];
  const candidateStates = [Array(81).fill(0), Array(81).fill(0)];
  let candidatesInitialized = false;
  let preferred = 0;
  let guard = 0;
  while (guard++ < 8000) {
    const open = [];
    for (const side of [0, 1]) {
      for (let row = 0; row < 9; row++) {
        for (let column = 0; column < 9; column++) {
          if (replay[side][row][column]) continue;
          open.push({ side, row, column, options: candidates(side, row, column) });
        }
      }
    }
    if (!open.length) break;
    for (const item of open) {
      const index = cellIndex(item.row, item.column);
      const raw = maskOf(item.options);
      candidateStates[item.side][index] = candidatesInitialized ? candidateStates[item.side][index] & raw : raw;
      item.options = bits(candidateStates[item.side][index]);
    }
    candidatesInitialized = true;
    const logical = findLogicalPlacement(open, preferred);
    for (const side of [0, 1]) {
      for (let row = 0; row < 9; row++) {
        for (let column = 0; column < 9; column++) {
          if (replay[side][row][column]) candidateStates[side][cellIndex(row, column)] = 0;
        }
      }
    }
    const advanced = logical
      ? null
      : findLocked(candidateStates) ||
        findSubset(candidateStates, false, 2) ||
        findSubset(candidateStates, true, 2) ||
        findSubset(candidateStates, false, 3) ||
        findSubset(candidateStates, true, 3) ||
        findRemotePairs(candidateStates) ||
        findSubset(candidateStates, false, 4) ||
        findSubset(candidateStates, true, 4) ||
        findXWing(candidateStates) ||
        findWing(candidateStates, "XY-Wing") ||
        findWing(candidateStates, "XYZ-Wing") ||
        findWing(candidateStates, "W-Wing") ||
        findPhistomefelRing(candidateStates);
    if (advanced) {
      const removed = advanced.removed.filter(
        (item) => !replay[item.side][item.row][item.column] && Boolean(candidateStates[item.side][cellIndex(item.row, item.column)] & bitFor(item.digit))
      );
      if (!removed.length) continue;
      for (const item of removed) candidateStates[item.side][cellIndex(item.row, item.column)] &= ~bitFor(item.digit);
      steps.push(advanced.technique);
      continue;
    }
    const fallback = [...open].sort((a, b) => (a.side === preferred ? -1 : 1) - (b.side === preferred ? -1 : 1) || a.options.length - b.options.length || a.row - b.row || a.column - b.column)[0];
    const picked = logical || fallback;
    const digit = logical ? logical.digit : solved[picked.side][picked.row][picked.column];
    const technique = logical ? logical.technique : "Brute Force";
    replay[picked.side][picked.row][picked.column] = digit;
    candidateStates[picked.side][cellIndex(picked.row, picked.column)] = 0;
    steps.push(technique);
    preferred = picked.side === 0 ? 1 : 0;
  }

  const scores = {
    "Full House": 4,
    "Naked Single": 4,
    "Hidden Single": 14,
    "Locked Candidates": 50,
    "Naked Pair": 60,
    "Hidden Pair": 70,
    "Naked Triple": 80,
    "Hidden Triple": 100,
    "Naked Quadruple": 120,
    "Hidden Quadruple": 150,
    "X-Wing": 140,
    "W-Wing": 150,
    "XY-Wing": 160,
    "XYZ-Wing": 180,
    "Remote Pairs": 110,
    "Phistomefel Ring": 200,
    "Brute Force": 10000,
  };
  const levels = {
    "Full House": "Beginner",
    "Naked Single": "Beginner",
    "Hidden Single": "Beginner",
    "Locked Candidates": "Medium",
    "Naked Pair": "Medium",
    "Hidden Pair": "Medium",
    "Naked Triple": "Medium",
    "Hidden Triple": "Medium",
    "Remote Pairs": "Medium",
    "Naked Quadruple": "Hard",
    "Hidden Quadruple": "Hard",
    "X-Wing": "Hard",
    "W-Wing": "Hard",
    "XY-Wing": "Hard",
    "XYZ-Wing": "Hard",
    "Phistomefel Ring": "Hard",
    "Brute Force": "Extreme",
  };
  const order = ["Beginner", "Easy", "Medium", "Tricky", "Hard", "Unfair", "Extreme", "Nightmare"];
  const caps = { Beginner: 400, Easy: 800, Medium: 1000, Tricky: 1150, Hard: 1600, Unfair: 1800, Extreme: 3000, Nightmare: Number.MAX_SAFE_INTEGER };
  let score = 0;
  let rating = "Beginner";
  let hardSteps = 0;
  for (const technique of steps) {
    const level = levels[technique] || "Nightmare";
    const floor = level === "Hard" ? "Tricky" : level;
    score += scores[technique] || 0;
    if (order.indexOf(floor) > order.indexOf(rating)) rating = floor;
    if (level === "Hard") hardSteps += 1;
  }
  if (hardSteps >= 2 && order.indexOf("Hard") > order.indexOf(rating)) rating = "Hard";
  while (order.indexOf(rating) < order.length - 1 && score > caps[rating]) rating = order[order.indexOf(rating) + 1];
  return { rating, score };
}
