// Walkthrough rating for Intersection Sums, Products, and Pencilmarks.
function rateIntersection(puzzleText, solutionText, mode) {
  const parts = String(puzzleText || "")
    .trim()
    .split(",")
    .map((part) => Number(part.trim()));
  const puzzle = parts.length === 81 ? parts : [];
  const solution = Array.from(String(solutionText || ""), (ch) => (ch >= "1" && ch <= "9" ? Number(ch) : 0));
  const neighbours = [];
  const peers = Array.from({ length: 81 }, () => []);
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
  for (let cell = 0; cell < 81; cell++) {
    const row = Math.floor(cell / 9);
    const col = cell % 9;
    const seen = new Set();
    for (let i = 0; i < 9; i++) {
      seen.add(row * 9 + i);
      seen.add(i * 9 + col);
    }
    const br = Math.floor(row / 3) * 3;
    const bc = Math.floor(col / 3) * 3;
    for (let r = 0; r < 3; r++) for (let c = 0; c < 3; c++) seen.add((br + r) * 9 + bc + c);
    seen.delete(cell);
    peers[cell] = [...seen];
    const list = [];
    if (row > 0) list.push(cell - 9);
    if (col > 0) list.push(cell - 1);
    if (col < 8) list.push(cell + 1);
    if (row < 8) list.push(cell + 9);
    neighbours[cell] = list;
  }
  const sees = (a, b) => peers[a].includes(b);
  const clueValue = (digits) => {
    if (mode === "pencilmark") return Number([...digits].sort((a, b) => a - b).join(""));
    return digits.reduce((value, digit) => (mode === "sum" ? value + digit : value * digit), mode === "sum" ? 0 : 1);
  };
  const values = new Uint8Array(81);
  const notes = Array.from({ length: 81 }, () => new Set([1, 2, 3, 4, 5, 6, 7, 8, 9]));
  const steps = [];
  const place = (technique, cell, digit) => {
    values[cell] = digit;
    notes[cell] = new Set();
    for (const peer of peers[cell]) notes[peer].delete(digit);
    steps.push(technique);
  };
  const nakedSingle = () => {
    for (let cell = 0; cell < 81; cell++) {
      if (!values[cell] && notes[cell].size === 1) {
        place("Naked Single", cell, [...notes[cell]][0]);
        return true;
      }
    }
    return false;
  };
  const hiddenSingle = () => {
    for (const unit of units) {
      for (let digit = 1; digit <= 9; digit++) {
        const spots = unit.filter((cell) => !values[cell] && notes[cell].has(digit));
        if (spots.length === 1) {
          place("Hidden Single", spots[0], digit);
          return true;
        }
      }
    }
    return false;
  };
  const lockedCandidates = () => {
    for (let box = 0; box < 9; box++) {
      const cells = units[18 + box];
      for (let digit = 1; digit <= 9; digit++) {
        const spots = cells.filter((cell) => !values[cell] && notes[cell].has(digit));
        if (spots.length < 2) continue;
        const rows = new Set(spots.map((cell) => Math.floor(cell / 9)));
        const cols = new Set(spots.map((cell) => cell % 9));
        if (rows.size === 1) {
          const row = [...rows][0];
          let removed = false;
          for (let col = 0; col < 9; col++) {
            const cell = row * 9 + col;
            if (!cells.includes(cell) && notes[cell].delete(digit)) removed = true;
          }
          if (removed) {
            steps.push("Locked Candidates");
            return true;
          }
        }
        if (cols.size === 1) {
          const col = [...cols][0];
          let removed = false;
          for (let row = 0; row < 9; row++) {
            const cell = row * 9 + col;
            if (!cells.includes(cell) && notes[cell].delete(digit)) removed = true;
          }
          if (removed) {
            steps.push("Locked Candidates");
            return true;
          }
        }
      }
    }
    return false;
  };
  const clueStep = () => {
    for (let cell = 0; cell < 81; cell++) {
      if (!puzzle[cell]) continue;
      const ns = neighbours[cell];
      const support = ns.map(() => new Set());
      const digits = new Array(ns.length);
      let any = false;
      const walk = (index) => {
        if (index === ns.length) {
          for (let i = 0; i < ns.length; i++) {
            for (let j = i + 1; j < ns.length; j++) {
              if (sees(ns[i], ns[j]) && digits[i] === digits[j]) return;
            }
          }
          if (clueValue(digits) !== puzzle[cell]) return;
          any = true;
          for (let i = 0; i < ns.length; i++) support[i].add(digits[i]);
          return;
        }
        const options = values[ns[index]] ? [values[ns[index]]] : [...notes[ns[index]]];
        for (const digit of options) {
          digits[index] = digit;
          walk(index + 1);
        }
      };
      walk(0);
      if (!any) return false;
      let removed = false;
      for (let i = 0; i < ns.length; i++) {
        const n = ns[i];
        if (values[n]) continue;
        for (const digit of [...notes[n]]) {
          if (!support[i].has(digit)) {
            notes[n].delete(digit);
            removed = true;
          }
        }
      }
      if (removed) {
        steps.push(mode === "sum" ? "Intersection sum" : mode === "product" ? "Intersection product" : "Intersection pencilmarks");
        return true;
      }
      for (const unit of units) {
        const positions = ns.map((n, i) => (unit.includes(n) ? i : -1)).filter((i) => i >= 0);
        if (!positions.length) continue;
        let mandatory = null;
        const digits2 = new Array(ns.length);
        const walk2 = (index) => {
          if (index === ns.length) {
            for (let i = 0; i < ns.length; i++) {
              for (let j = i + 1; j < ns.length; j++) {
                if (sees(ns[i], ns[j]) && digits2[i] === digits2[j]) return;
              }
            }
            if (clueValue(digits2) !== puzzle[cell]) return;
            const present = new Set(positions.map((i) => digits2[i]));
            mandatory = mandatory ? new Set([...mandatory].filter((digit) => present.has(digit))) : present;
            return;
          }
          const options = values[ns[index]] ? [values[ns[index]]] : [...notes[ns[index]]];
          for (const digit of options) {
            digits2[index] = digit;
            walk2(index + 1);
          }
        };
        walk2(0);
        if (!mandatory || !mandatory.size) continue;
        let locked = false;
        for (const other of unit) {
          if (ns.includes(other) || values[other]) continue;
          for (const digit of mandatory) {
            if (notes[other].delete(digit)) locked = true;
          }
        }
        if (locked) {
          steps.push("Locked candidates (Intersection)");
          return true;
        }
      }
    }
    return false;
  };
  let guard = 0;
  while (values.some((value) => !value) && guard++ < 4000) {
    if (nakedSingle() || hiddenSingle() || clueStep() || lockedCandidates()) continue;
    const open = [];
    for (let i = 0; i < 81; i++) if (!values[i]) open.push(i);
    open.sort((a, b) => notes[a].size - notes[b].size);
    if (!open.length || !solution[open[0]]) break;
    place("Brute force", open[0], solution[open[0]]);
  }
  const scores = {
    "Naked Single": 4,
    "Hidden Single": 14,
    "Locked Candidates": 50,
    "Intersection sum": 10,
    "Intersection product": 10,
    "Intersection pencilmarks": 10,
    "Locked candidates (Intersection)": 50,
    "Brute force": 10000,
  };
  const levels = {
    "Naked Single": "Beginner",
    "Hidden Single": "Beginner",
    "Locked Candidates": "Medium",
    "Intersection sum": "Easy",
    "Intersection product": "Easy",
    "Intersection pencilmarks": "Easy",
    "Locked candidates (Intersection)": "Medium",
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
