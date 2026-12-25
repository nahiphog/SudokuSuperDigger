// Logical walkthrough rating for Classic 16x16.
function rateClassic16(puzzleText, solutionText) {
  const puzzle = parseTokens(puzzleText);
  const solution = parseTokens(solutionText);
  const digits = Array.from({ length: 16 }, (_, i) => i + 1);
  const units = [];
  for (let r = 0; r < 16; r++) units.push(Array.from({ length: 16 }, (_, c) => r * 16 + c));
  for (let c = 0; c < 16; c++) units.push(Array.from({ length: 16 }, (_, r) => r * 16 + c));
  for (let br = 0; br < 4; br++) {
    for (let bc = 0; bc < 4; bc++) {
      const box = [];
      for (let r = 0; r < 4; r++) for (let c = 0; c < 4; c++) box.push((br * 4 + r) * 16 + bc * 4 + c);
      units.push(box);
    }
  }
  const peers = Array.from({ length: 256 }, () => new Set());
  for (const unit of units) {
    for (const a of unit) for (const b of unit) if (a !== b) peers[a].add(b);
  }
  const working = puzzle.slice();
  const notes = {};
  const candidatesFor = (index) => {
    const used = new Set();
    for (const peer of peers[index]) if (working[peer]) used.add(working[peer]);
    return digits.filter((digit) => !used.has(digit));
  };
  for (let i = 0; i < 256; i++) if (!working[i]) notes[i] = new Set(candidatesFor(i));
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
    for (let i = 0; i < 256; i++) {
      if (!working[i] && notes[i]?.size === 1) {
        place("Naked Single", i, [...notes[i]][0]);
        return true;
      }
    }
    return false;
  }
  function hiddenSingle() {
    for (const house of units) {
      for (const digit of digits) {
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
    for (let b = 0; b < 16; b++) {
      const box = units[32 + b];
      for (const digit of digits) {
        const places = box.filter((index) => !working[index] && notes[index]?.has(digit));
        if (places.length < 2) continue;
        const rows = new Set(places.map((index) => (index / 16) | 0));
        const cols = new Set(places.map((index) => index % 16));
        if (rows.size === 1) {
          const row = [...rows][0];
          const changes = [];
          for (let c = 0; c < 16; c++) {
            const index = row * 16 + c;
            if (!box.includes(index) && notes[index]?.has(digit)) changes.push({ index, digit });
          }
          if (eliminate("Locked Candidates", changes)) return true;
        }
        if (cols.size === 1) {
          const col = [...cols][0];
          const changes = [];
          for (let r = 0; r < 16; r++) {
            const index = r * 16 + col;
            if (!box.includes(index) && notes[index]?.has(digit)) changes.push({ index, digit });
          }
          if (eliminate("Locked Candidates", changes)) return true;
        }
      }
    }
    return false;
  }
  function nakedSubset(size) {
    for (const house of units) {
      const blanks = house.filter((index) => notes[index]);
      if (blanks.length > 12) continue;
      for (const group of combinations(blanks, size)) {
        const union = new Set(group.flatMap((index) => [...notes[index]]));
        if (union.size !== size || group.some((index) => notes[index].size < 2 || notes[index].size > size)) continue;
        const changes = blanks
          .filter((index) => !group.includes(index))
          .flatMap((index) => [...union].filter((digit) => notes[index].has(digit)).map((digit) => ({ index, digit })));
        if (eliminate(size === 2 ? "Naked Pair" : "Naked Triple", changes)) return true;
      }
    }
    return false;
  }
  function hiddenSubset(size) {
    for (const house of units) {
      const blanks = house.filter((index) => notes[index]);
      const missing = digits.filter((digit) => !house.some((index) => working[index] === digit));
      if (missing.length > 10) continue;
      for (const group of combinations(missing, size)) {
        const places = blanks.filter((index) => group.some((digit) => notes[index].has(digit)));
        if (places.length !== size) continue;
        const changes = [];
        for (const index of places) {
          for (const digit of notes[index]) if (!group.includes(digit)) changes.push({ index, digit });
        }
        if (eliminate(size === 2 ? "Hidden Pair" : "Hidden Triple", changes)) return true;
      }
    }
    return false;
  }
  function xWing() {
    for (const digit of digits) {
      for (let r1 = 0; r1 < 16; r1++) {
        const cols1 = [];
        for (let c = 0; c < 16; c++) if (notes[r1 * 16 + c]?.has(digit)) cols1.push(c);
        if (cols1.length !== 2) continue;
        for (let r2 = r1 + 1; r2 < 16; r2++) {
          const cols2 = [];
          for (let c = 0; c < 16; c++) if (notes[r2 * 16 + c]?.has(digit)) cols2.push(c);
          if (cols2.length !== 2 || cols1[0] !== cols2[0] || cols1[1] !== cols2[1]) continue;
          const changes = [];
          for (let r = 0; r < 16; r++) {
            if (r === r1 || r === r2) continue;
            for (const c of cols1) if (notes[r * 16 + c]?.has(digit)) changes.push({ index: r * 16 + c, digit });
          }
          if (eliminate("X-Wing", changes)) return true;
        }
      }
    }
    return false;
  }

  let guard = 0;
  while (working.some((value) => !value) && guard++ < 2000) {
    if (nakedSingle() || hiddenSingle() || lockedCandidates() || nakedSubset(2) || hiddenSubset(2) || nakedSubset(3) || hiddenSubset(3) || xWing()) continue;
    const open = [];
    for (let i = 0; i < 256; i++) if (!working[i]) open.push(i);
    open.sort((a, b) => (notes[a]?.size || 99) - (notes[b]?.size || 99));
    place("Trial and error", open[0], solution[open[0]]);
  }

  const scores = {
    "Naked Single": 4,
    "Hidden Single": 14,
    "Locked Candidates": 50,
    "Naked Pair": 60,
    "Hidden Pair": 70,
    "Naked Triple": 80,
    "Hidden Triple": 100,
    "X-Wing": 140,
    "Trial and error": 10000,
  };
  const levels = {
    "Naked Single": "Beginner",
    "Hidden Single": "Beginner",
    "Locked Candidates": "Medium",
    "Naked Pair": "Medium",
    "Hidden Pair": "Medium",
    "Naked Triple": "Medium",
    "Hidden Triple": "Medium",
    "X-Wing": "Hard",
    "Trial and error": "Extreme",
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

function parseTokens(text) {
  const raw = String(text || "").trim();
  const compact = raw.replace(/\s+/g, "");
  if (compact.length === 256 && /^[0-9A-Ga-g.]+$/.test(compact) && !/\d{2}/.test(raw)) {
    return Array.from(compact, (ch) => {
      if (ch === "." || ch === "0") return 0;
      if (ch >= "1" && ch <= "9") return Number(ch);
      return ch.toUpperCase().charCodeAt(0) - 55;
    });
  }
  const tokens = raw.split(/[\s,]+/).filter(Boolean);
  return tokens.map((token) => (token === "." || token === "0" ? 0 : Number(token)));
}
