// Walkthrough rating for Extended Sudoku Version 2, matching the published technique weights.
function rateExtended(puzzleText, solutionText) {
  const isBlack = (index) => {
    const row = Math.floor(index / 12);
    const col = index % 12;
    const br = Math.floor(row / 3);
    const bc = Math.floor(col / 3);
    return (br === 0 && bc === 3) || (br === 1 && bc === 1) || (br === 2 && bc === 2) || (br === 3 && bc === 0);
  };
  const puzzle = Array.from(String(puzzleText || ""), (ch) => (ch >= "1" && ch <= "9" ? Number(ch) : 0));
  const solution = Array.from(String(solutionText || ""), (ch) => (ch >= "1" && ch <= "9" ? Number(ch) : 0));
  const units = [];
  for (let r = 0; r < 12; r++) {
    const row = [];
    for (let c = 0; c < 12; c++) if (!isBlack(r * 12 + c)) row.push(r * 12 + c);
    units.push(row);
  }
  for (let c = 0; c < 12; c++) {
    const col = [];
    for (let r = 0; r < 12; r++) if (!isBlack(r * 12 + c)) col.push(r * 12 + c);
    units.push(col);
  }
  for (let br = 0; br < 4; br++) {
    for (let bc = 0; bc < 4; bc++) {
      if (isBlack(br * 3 * 12 + bc * 3)) continue;
      const box = [];
      for (let r = 0; r < 3; r++) for (let c = 0; c < 3; c++) box.push((br * 3 + r) * 12 + bc * 3 + c);
      units.push(box);
    }
  }
  const active = [];
  for (let i = 0; i < 144; i++) if (!isBlack(i)) active.push(i);
  const peers = Array.from({ length: 144 }, () => new Set());
  for (const unit of units) for (const a of unit) for (const b of unit) if (a !== b) peers[a].add(b);
  const working = Array(144).fill(0);
  const notes = {};
  const candidatesFor = (index) => {
    const used = new Set();
    for (const peer of peers[index]) if (working[peer]) used.add(working[peer]);
    return [1, 2, 3, 4, 5, 6, 7, 8, 9].filter((digit) => !used.has(digit));
  };
  for (const index of active) if (puzzle[index]) working[index] = puzzle[index];
  for (const index of active) if (!working[index]) notes[index] = new Set(candidatesFor(index));
  const steps = [];
  const place = (technique, index, digit) => {
    working[index] = digit;
    delete notes[index];
    for (const peer of peers[index]) notes[peer]?.delete(digit);
    steps.push(technique);
  };
  const eliminate = (technique, changes) => {
    const actual = changes.filter(({ index, digit }) => notes[index]?.has(digit));
    if (!actual.length) return false;
    for (const { index, digit } of actual) notes[index].delete(digit);
    steps.push(technique);
    return true;
  };
  const combinations = (items, size) =>
    size === 0 ? [[]] : items.length < size ? [] : combinations(items.slice(1), size - 1).map((group) => [items[0], ...group]).concat(combinations(items.slice(1), size));
  function nakedSingle() {
    for (const index of active) {
      if (!working[index] && notes[index]?.size === 1) {
        place("Naked Single", index, [...notes[index]][0]);
        return true;
      }
    }
    return false;
  }
  function hiddenSingle() {
    for (const house of units) {
      for (let digit = 1; digit <= 9; digit++) {
        if (house.some((index) => working[index] === digit)) continue;
        const places = house.filter((index) => !working[index] && notes[index]?.has(digit));
        if (places.length === 1) {
          place("Hidden Single", places[0], digit);
          return true;
        }
      }
    }
    return false;
  }
  function lockedCandidates() {
    for (let b = 24; b < units.length; b++) {
      const box = units[b];
      for (let digit = 1; digit <= 9; digit++) {
        const places = box.filter((index) => !working[index] && notes[index]?.has(digit));
        if (places.length < 2) continue;
        const rows = new Set(places.map((index) => Math.floor(index / 12)));
        const cols = new Set(places.map((index) => index % 12));
        if (rows.size === 1) {
          const row = [...rows][0];
          const changes = [];
          for (let c = 0; c < 12; c++) {
            const index = row * 12 + c;
            if (!isBlack(index) && !box.includes(index) && notes[index]?.has(digit)) changes.push({ index, digit });
          }
          if (eliminate("Locked Candidates", changes)) return true;
        }
        if (cols.size === 1) {
          const col = [...cols][0];
          const changes = [];
          for (let r = 0; r < 12; r++) {
            const index = r * 12 + col;
            if (!isBlack(index) && !box.includes(index) && notes[index]?.has(digit)) changes.push({ index, digit });
          }
          if (eliminate("Locked Candidates", changes)) return true;
        }
      }
    }
    return false;
  }
  function nakedSubset(size) {
    const name = size === 2 ? "Naked Pair" : size === 3 ? "Naked Triple" : "Naked Quad";
    for (const house of units) {
      const open = house.filter((index) => !working[index] && notes[index] && notes[index].size > 1 && notes[index].size <= size);
      for (const group of combinations(open, size)) {
        const digits = new Set();
        for (const index of group) for (const digit of notes[index]) digits.add(digit);
        if (digits.size !== size) continue;
        const changes = [];
        for (const index of house) {
          if (group.includes(index) || working[index]) continue;
          for (const digit of digits) if (notes[index]?.has(digit)) changes.push({ index, digit });
        }
        if (eliminate(name, changes)) return true;
      }
    }
    return false;
  }
  function hiddenSubset(size) {
    const name = size === 2 ? "Hidden Pair" : size === 3 ? "Hidden Triple" : "Hidden Quad";
    for (const house of units) {
      const digits = [];
      for (let digit = 1; digit <= 9; digit++) {
        if (house.some((index) => working[index] === digit)) continue;
        const places = house.filter((index) => !working[index] && notes[index]?.has(digit));
        if (places.length >= 2 && places.length <= size) digits.push(digit);
      }
      for (const group of combinations(digits, size)) {
        const places = house.filter((index) => !working[index] && group.some((digit) => notes[index]?.has(digit)));
        if (places.length !== size) continue;
        const changes = [];
        for (const index of places) {
          for (const digit of notes[index]) if (!group.includes(digit)) changes.push({ index, digit });
        }
        if (eliminate(name, changes)) return true;
      }
    }
    return false;
  }
  let guard = 0;
  while (active.some((index) => !working[index]) && guard++ < 4000) {
    if (nakedSingle() || hiddenSingle() || lockedCandidates() || nakedSubset(2) || hiddenSubset(2) || nakedSubset(3) || hiddenSubset(3) || nakedSubset(4) || hiddenSubset(4)) continue;
    const open = active.filter((index) => !working[index]).sort((a, b) => (notes[a]?.size || 99) - (notes[b]?.size || 99));
    place("Brute force", open[0], solution[open[0]]);
  }
  const scores = {
    "Naked Single": 4,
    "Hidden Single": 14,
    "Locked Candidates": 50,
    "Naked Pair": 60,
    "Naked Triple": 80,
    "Hidden Pair": 70,
    "Hidden Triple": 100,
    "Naked Quad": 120,
    "Hidden Quad": 150,
    "Brute force": 10000,
  };
  const levels = {
    "Naked Single": "Beginner",
    "Hidden Single": "Beginner",
    "Locked Candidates": "Medium",
    "Naked Pair": "Medium",
    "Hidden Pair": "Medium",
    "Naked Triple": "Medium",
    "Hidden Triple": "Medium",
    "Naked Quad": "Hard",
    "Hidden Quad": "Hard",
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
