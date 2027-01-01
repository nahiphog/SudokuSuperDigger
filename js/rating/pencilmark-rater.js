// Walkthrough rating for Pencilmark 2 and Pencilmark 3.
function ratePencilmark(puzzleText, solutionText) {
  const tokens = String(puzzleText || "").split(",");
  const solution = Array.from(String(solutionText || ""), (ch) => Number(ch));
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

  const working = Array(81).fill(0);
  const notes = {};
  for (let i = 0; i < 81; i++) {
    const token = (tokens[i] || ".").trim();
    const set = new Set([1, 2, 3, 4, 5, 6, 7, 8, 9]);
    if (token && token !== "." && token !== "0") {
      set.clear();
      for (const ch of token) set.add(Number(ch));
    }
    notes[i] = set;
  }
  const steps = [];
  const place = (technique, index, digit) => {
    working[index] = digit;
    delete notes[index];
    for (const peer of peers[index]) notes[peer]?.delete(digit);
    steps.push(technique);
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
  const nakedPair = () => {
    for (const unit of units) {
      const open = unit.filter((cell) => !working[cell]);
      for (let a = 0; a < open.length; a++) {
        for (let b = a + 1; b < open.length; b++) {
          const left = notes[open[a]];
          const right = notes[open[b]];
          if (!left || !right || left.size !== 2 || right.size !== 2) continue;
          if ([...left].some((digit) => !right.has(digit))) continue;
          let removed = false;
          for (const cell of open) {
            if (cell === open[a] || cell === open[b]) continue;
            for (const digit of left) {
              if (notes[cell].delete(digit)) removed = true;
            }
          }
          if (removed) {
            steps.push("Naked Pair");
            return true;
          }
        }
      }
    }
    return false;
  };

  let guard = 0;
  while (working.some((value) => !value) && guard++ < 2000) {
    if (nakedSingle() || hiddenSingle() || locked() || nakedPair()) continue;
    const open = [];
    for (let i = 0; i < 81; i++) if (!working[i]) open.push(i);
    open.sort((a, b) => (notes[a]?.size || 99) - (notes[b]?.size || 99));
    place("Brute force", open[0], solution[open[0]]);
  }

  const scores = {
    "Naked Single": 4,
    "Hidden Single": 14,
    "Locked Candidates": 50,
    "Naked Pair": 60,
    "Brute force": 10000,
  };
  const levels = {
    "Naked Single": "Beginner",
    "Hidden Single": "Beginner",
    "Locked Candidates": "Medium",
    "Naked Pair": "Medium",
    "Brute force": "Extreme",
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
