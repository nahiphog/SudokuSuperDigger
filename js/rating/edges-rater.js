// Walkthrough rating for the Edges variants.
function rateEdges(puzzleText, solutionText, variant) {
  const parts = String(puzzleText || "").split("|");
  const inside = parts[0] || "";
  const sides = parts.slice(1);
  const clues = Array(36).fill(-1);
  for (let side = 0; side < sides.length && side < 4; side++) {
    const tokens = sides[side].split(",");
    for (let i = 0; i < 9; i++) {
      const token = (tokens[i] || ".").trim();
      if (token && token !== ".") clues[side * 9 + i] = Number(token);
    }
  }
  const solution = Array.from(String(solutionText || ""), (ch) => Number(ch));
  const slots = variant === "skyscraper" || variant === "x-sums" || variant === "sum-before-nine" ? 36 : 18;
  const cellsOf = (index) => {
    if (index < 9) return Array.from({ length: 9 }, (_, j) => index * 9 + j);
    if (index < 18) return Array.from({ length: 9 }, (_, j) => j * 9 + (index - 9));
    if (index < 27) return Array.from({ length: 9 }, (_, j) => (index - 18) * 9 + (8 - j));
    return Array.from({ length: 9 }, (_, j) => (8 - j) * 9 + (index - 27));
  };
  const units = [];
  for (let i = 0; i < 9; i++) {
    units.push(Array.from({ length: 9 }, (_, j) => i * 9 + j));
    units.push(Array.from({ length: 9 }, (_, j) => j * 9 + i));
    const box = [];
    const br = Math.floor(i / 3) * 3;
    const bc = (i % 3) * 3;
    for (let r = 0; r < 3; r++) for (let c = 0; c < 3; c++) box.push((br + r) * 9 + bc + c);
    units.push(box);
  }
  const peers = Array.from({ length: 81 }, () => new Set());
  for (const unit of units) for (const a of unit) for (const b of unit) if (a !== b) peers[a].add(b);

  const lineOk = (line, clue) => {
    if (variant === "sandwich") {
      const a = line.indexOf(1);
      const b = line.indexOf(9);
      if (a < 0 || b < 0) return false;
      let sum = 0;
      for (let i = Math.min(a, b) + 1; i < Math.max(a, b); i++) sum += line[i];
      return sum === clue;
    }
    if (variant === "edge-difference") return Math.abs(line[0] - line[8]) === clue;
    if (variant === "skyscraper") {
      let tallest = 0;
      let visible = 0;
      for (const height of line) if (height > tallest) { tallest = height; visible++; }
      return visible === clue;
    }
    if (variant === "x-sums") {
      let sum = 0;
      for (let i = 0; i < line[0]; i++) sum += line[i];
      return sum === clue;
    }
    const end = line.indexOf(9);
    if (end < 0) return false;
    let sum = 0;
    for (let i = 0; i < end; i++) sum += line[i];
    return sum === clue;
  };

  const linePossible = (masks, clue) => {
    const memo = new Map();
    const visit = (p, used, line) => {
      if (p === 9) return lineOk(line, clue);
      const key = (p << 9) | used;
      if (memo.has(key)) return memo.get(key);
      let ok = false;
      for (let digit = 1; digit <= 9; digit++) {
        if (!(masks[p] & (1 << (digit - 1))) || used & (1 << (digit - 1))) continue;
        line[p] = digit;
        if (visit(p + 1, used | (1 << (digit - 1)), line)) {
          ok = true;
          break;
        }
      }
      memo.set(key, ok);
      return ok;
    };
    return visit(0, 0, Array(9).fill(0));
  };

  const working = Array(81).fill(0);
  const notes = {};
  for (let i = 0; i < 81; i++) {
    if (inside[i] >= "1" && inside[i] <= "9") working[i] = Number(inside[i]);
    else notes[i] = new Set([1, 2, 3, 4, 5, 6, 7, 8, 9]);
  }
  for (let i = 0; i < 81; i++) {
    if (!working[i]) continue;
    for (const peer of peers[i]) notes[peer]?.delete(working[i]);
  }
  const steps = [];
  const place = (technique, index, digit) => {
    working[index] = digit;
    delete notes[index];
    for (const peer of peers[index]) notes[peer]?.delete(digit);
    steps.push(technique);
  };
  const masksOf = (cells) => cells.map((cell) => {
    if (working[cell]) return 1 << (working[cell] - 1);
    let mask = 0;
    for (const digit of notes[cell] || []) mask |= 1 << (digit - 1);
    return mask;
  });
  const filterLines = () => {
    let changed = false;
    for (let index = 0; index < slots; index++) {
      if (clues[index] < 0) continue;
      const cells = cellsOf(index);
      const masks = masksOf(cells);
      for (let j = 0; j < 9; j++) {
        const cell = cells[j];
        if (!notes[cell]) continue;
        for (const digit of [...notes[cell]]) {
          const trial = masks.slice();
          trial[j] = 1 << (digit - 1);
          if (!linePossible(trial, clues[index])) {
            notes[cell].delete(digit);
            changed = true;
          }
        }
      }
    }
    if (changed) steps.push("Outside clue");
    return changed;
  };
  const nakedSingle = () => {
    for (let i = 0; i < 81; i++) {
      if (!working[i] && notes[i]?.size === 1) {
        place("Naked Single", i, [...notes[i]][0]);
        return true;
      }
    }
    return false;
  };
  const hiddenSingle = () => {
    for (const unit of units) {
      for (let digit = 1; digit <= 9; digit++) {
        const spots = unit.filter((cell) => !working[cell] && notes[cell]?.has(digit));
        if (spots.length === 1) {
          place("Hidden Single", spots[0], digit);
          return true;
        }
      }
    }
    return false;
  };
  const locked = () => {
    for (const unit of units) {
      for (let digit = 1; digit <= 9; digit++) {
        const spots = unit.filter((cell) => !working[cell] && notes[cell]?.has(digit));
        if (spots.length < 2) continue;
        const sameRow = spots.every((cell) => Math.floor(cell / 9) === Math.floor(spots[0] / 9));
        const sameCol = spots.every((cell) => cell % 9 === spots[0] % 9);
        const sameBox = spots.every((cell) => Math.floor(cell / 27) === Math.floor(spots[0] / 27) && Math.floor((cell % 9) / 3) === Math.floor((spots[0] % 9) / 3));
        let removed = false;
        for (let cell = 0; cell < 81; cell++) {
          if (working[cell] || spots.includes(cell) || !notes[cell]?.has(digit)) continue;
          const row = Math.floor(cell / 9) === Math.floor(spots[0] / 9);
          const col = cell % 9 === spots[0] % 9;
          const box = Math.floor(cell / 27) === Math.floor(spots[0] / 27) && Math.floor((cell % 9) / 3) === Math.floor((spots[0] % 9) / 3);
          if ((sameBox && (sameRow ? row : sameCol && col)) || ((sameRow || sameCol) && box)) {
            notes[cell].delete(digit);
            removed = true;
          }
        }
        if (removed) {
          steps.push("Locked Candidates");
          return true;
        }
      }
    }
    return false;
  };

  let guard = 0;
  while (working.some((value) => !value) && guard++ < 4000) {
    if (filterLines() || nakedSingle() || hiddenSingle() || locked()) continue;
    const open = [];
    for (let i = 0; i < 81; i++) if (!working[i]) open.push(i);
    open.sort((a, b) => (notes[a]?.size || 99) - (notes[b]?.size || 99));
    place("Brute force", open[0], solution[open[0]]);
  }

  const scores = { "Naked Single": 4, "Hidden Single": 14, "Outside clue": 10, "Locked Candidates": 50, "Brute force": 10000 };
  const levels = { "Naked Single": "Beginner", "Hidden Single": "Beginner", "Outside clue": "Easy", "Locked Candidates": "Medium", "Brute force": "Extreme" };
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
