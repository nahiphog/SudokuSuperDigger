// Walkthrough rating for Either Or Sudoku border clues.
function rateEitherOr(puzzleText, solutionText) {
  const clues = Array.from(String(puzzleText || ""), (ch) => (ch >= "1" && ch <= "9" ? Number(ch) : 0));
  const solution = Array.from(String(solutionText || ""), (ch) => Number(ch));
  const borders = [];
  for (let r = 0; r < 9; r++) for (let c = 0; c < 8; c++) borders.push({ a: r * 9 + c, b: r * 9 + c + 1, digit: clues[borders.length] });
  for (let c = 0; c < 9; c++) for (let r = 0; r < 8; r++) borders.push({ a: r * 9 + c, b: (r + 1) * 9 + c, digit: clues[borders.length] });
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
  const sharesHouse = (a, b) => {
    const rowA = Math.floor(a / 9);
    const colA = a % 9;
    const rowB = Math.floor(b / 9);
    const colB = b % 9;
    return rowA === rowB || colA === colB || (Math.floor(rowA / 3) === Math.floor(rowB / 3) && Math.floor(colA / 3) === Math.floor(colB / 3));
  };
  const working = Array(81).fill(0);
  const notes = {};
  for (let i = 0; i < 81; i++) notes[i] = new Set([1, 2, 3, 4, 5, 6, 7, 8, 9]);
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
  for (const edge of borders) {
    if (!edge.digit) continue;
    const changes = [];
    for (let cell = 0; cell < 81; cell++) {
      if (cell !== edge.a && cell !== edge.b && sharesHouse(cell, edge.a) && sharesHouse(cell, edge.b)) {
        changes.push({ index: cell, digit: edge.digit });
      }
    }
    eliminate("Snyder", changes);
  }
  function borderForce() {
    for (const edge of borders) {
      if (!edge.digit) continue;
      const aHas = working[edge.a] === edge.digit || notes[edge.a]?.has(edge.digit);
      const bHas = working[edge.b] === edge.digit || notes[edge.b]?.has(edge.digit);
      if (!aHas && !working[edge.b] && notes[edge.b]?.has(edge.digit)) {
        place("Border Force", edge.b, edge.digit);
        return true;
      }
      if (!bHas && !working[edge.a] && notes[edge.a]?.has(edge.digit)) {
        place("Border Force", edge.a, edge.digit);
        return true;
      }
    }
    return false;
  }
  function nakedSingle() {
    for (let i = 0; i < 81; i++) {
      if (!working[i] && notes[i]?.size === 1) {
        place("Naked Single", i, [...notes[i]][0]);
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
    for (let b = 0; b < 9; b++) {
      const box = units[18 + b];
      for (let digit = 1; digit <= 9; digit++) {
        const places = box.filter((index) => !working[index] && notes[index]?.has(digit));
        if (places.length < 2) continue;
        const rows = new Set(places.map((index) => Math.floor(index / 9)));
        const cols = new Set(places.map((index) => index % 9));
        if (rows.size === 1) {
          const row = [...rows][0];
          const changes = [];
          for (let c = 0; c < 9; c++) {
            const index = row * 9 + c;
            if (!box.includes(index) && notes[index]?.has(digit)) changes.push({ index, digit });
          }
          if (eliminate("Locked Candidates", changes)) return true;
        }
        if (cols.size === 1) {
          const col = [...cols][0];
          const changes = [];
          for (let r = 0; r < 9; r++) {
            const index = r * 9 + col;
            if (!box.includes(index) && notes[index]?.has(digit)) changes.push({ index, digit });
          }
          if (eliminate("Locked Candidates", changes)) return true;
        }
      }
    }
    return false;
  }
  function nakedPair() {
    for (const house of units) {
      const open = house.filter((index) => !working[index] && notes[index]?.size === 2);
      for (let i = 0; i < open.length; i++) {
        for (let j = i + 1; j < open.length; j++) {
          const a = [...notes[open[i]]].sort().join("");
          const b = [...notes[open[j]]].sort().join("");
          if (a !== b) continue;
          const digits = [...notes[open[i]]];
          const changes = [];
          for (const index of house) {
            if (index === open[i] || index === open[j] || working[index]) continue;
            for (const digit of digits) if (notes[index]?.has(digit)) changes.push({ index, digit });
          }
          if (eliminate("Naked Pair", changes)) return true;
        }
      }
    }
    return false;
  }
  let guard = 0;
  while (working.some((value) => !value) && guard++ < 2000) {
    if (borderForce() || nakedSingle() || hiddenSingle() || lockedCandidates() || nakedPair()) continue;
    const open = [];
    for (let i = 0; i < 81; i++) if (!working[i]) open.push(i);
    open.sort((a, b) => (notes[a]?.size || 99) - (notes[b]?.size || 99));
    place("Brute force", open[0], solution[open[0]]);
  }
  const scores = {
    Snyder: 0,
    "Border Force": 14,
    "Naked Single": 4,
    "Hidden Single": 14,
    "Locked Candidates": 50,
    "Naked Pair": 60,
    "Brute force": 10000,
  };
  const levels = {
    Snyder: "Beginner",
    "Border Force": "Beginner",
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
