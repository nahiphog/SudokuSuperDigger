// Gattai difficulty rating, matching nahiphog/GattaiSudoku walkthrough scores.
function rateGattai(puzzleText, solutionText, layout = "slide") {
  const digits = [1, 2, 3, 4, 5, 6, 7, 8, 9];
  const rectangle = layout === "rectangle";
  const width = rectangle ? 9 : 12;
  const size = rectangle ? 108 : 144;
  const grids = rectangle ? [["Grid 1", 0, 0], ["Grid 2", 3, 0]] : [["Grid 1", 0, 0], ["Grid 2", 3, 3]];
  const units = [];
  for (const [name, rowOffset, columnOffset] of grids) {
    for (let number = 0; number < 9; number += 1) {
      units.push([`${name} row ${number + 1}`, Array.from({ length: 9 }, (_, column) => (rowOffset + number) * width + columnOffset + column)]);
      units.push([`${name} column ${number + 1}`, Array.from({ length: 9 }, (_, row) => (rowOffset + row) * width + columnOffset + number)]);
    }
    for (let boxRow = 0; boxRow < 3; boxRow += 1) for (let boxColumn = 0; boxColumn < 3; boxColumn += 1) {
      units.push([`${name} house ${boxRow + 1},${boxColumn + 1}`, Array.from({ length: 9 }, (_, cell) => (rowOffset + boxRow * 3 + Math.floor(cell / 3)) * width + columnOffset + boxColumn * 3 + cell % 3)]);
    }
  }
  const active = [...new Set(units.flatMap(([, unit]) => unit))];
  const housesFor = Object.fromEntries(active.map(index => [index, units.filter(([, unit]) => unit.includes(index)).map(([, unit]) => unit)]));
  const peersFor = index => [...new Set(housesFor[index].flat().filter(other => other !== index))];

  const puzzle = Array.from(puzzleText, (ch, index) => (ch >= "1" && ch <= "9" ? Number(ch) : 0));
  const solution = Array.from(solutionText, (ch) => (ch >= "1" && ch <= "9" ? Number(ch) : 0));
  const working = Array(size).fill(0);
  for (const index of active) if (puzzle[index]) working[index] = puzzle[index];

  const candidatesFor = index => {
    const used = new Set();
    peersFor(index).forEach(other => { if (working[other]) used.add(working[other]); });
    return digits.filter(digit => !used.has(digit));
  };
  const notes = Object.fromEntries(active.filter(index => !working[index]).map(index => [index, new Set(candidatesFor(index))]));
  const combinations = (items, size) => size === 0 ? [[]] : items.length < size ? [] : combinations(items.slice(1), size - 1).map(group => [items[0], ...group]).concat(combinations(items.slice(1), size));
  const steps = [];
  const place = (technique, index, digit) => {
    working[index] = digit;
    delete notes[index];
    peersFor(index).forEach(peer => notes[peer]?.delete(digit));
    steps.push(technique);
  };
  const eliminate = (technique, changes) => {
    const actual = changes.filter(({ index, digit }) => notes[index]?.has(digit));
    if (!actual.length) return false;
    actual.forEach(({ index, digit }) => notes[index].delete(digit));
    steps.push(technique);
    return true;
  };
  function fullHouse() {
    for (const [, house] of units) {
      const blanks = house.filter(index => !working[index]);
      const missing = digits.filter(digit => !house.some(index => working[index] === digit));
      if (blanks.length === 1 && missing.length === 1) { place("Full House", blanks[0], missing[0]); return true; }
    }
    return false;
  }
  function nakedSingle() {
    for (const index of active) if (!working[index] && notes[index]?.size === 1) {
      place("Naked Single", index, [...notes[index]][0]);
      return true;
    }
    return false;
  }
  function hiddenSingle() {
    for (const [, house] of units) for (const digit of digits) {
      if (house.some(index => working[index] === digit)) continue;
      const places = house.filter(index => !working[index] && notes[index]?.has(digit));
      if (places.length === 1) { place("Hidden Single", places[0], digit); return true; }
    }
    return false;
  }
  function nakedSubset(size) {
    for (const [, house] of units) {
      const blanks = house.filter(index => notes[index]);
      for (const group of combinations(blanks, size)) {
        const union = new Set(group.flatMap(index => [...notes[index]]));
        if (union.size !== size || group.some(index => notes[index].size < 2 || notes[index].size > size)) continue;
        const changes = blanks.filter(index => !group.includes(index)).flatMap(index => [...union].filter(digit => notes[index].has(digit)).map(digit => ({ index, digit })));
        if (eliminate(`Naked ${["", "", "Pair", "Triple", "Quad"][size]}`, changes)) return true;
      }
    }
    return false;
  }
  function hiddenSubset(size) {
    for (const [, house] of units) {
      const blanks = house.filter(index => notes[index]);
      const missing = digits.filter(digit => !house.some(index => working[index] === digit));
      for (const digitsGroup of combinations(missing, size)) {
        const cells = [...new Set(digitsGroup.flatMap(digit => blanks.filter(index => notes[index].has(digit))))];
        if (cells.length !== size) continue;
        const changes = cells.flatMap(index => [...notes[index]].filter(digit => !digitsGroup.includes(digit)).map(digit => ({ index, digit })));
        if (eliminate(`Hidden ${["", "", "Pair", "Triple", "Quad"][size]}`, changes)) return true;
      }
    }
    return false;
  }
  function intersections() {
    for (const [grid, rowOffset, columnOffset] of [["Grid 1", 0, 0], ["Grid 2", 3, 3]]) {
      for (let boxRow = 0; boxRow < 3; boxRow += 1) for (let boxColumn = 0; boxColumn < 3; boxColumn += 1) {
        const box = units.find(([label]) => label === `${grid} house ${boxRow + 1},${boxColumn + 1}`)[1];
        for (const digit of digits) {
          const positions = box.filter(index => notes[index]?.has(digit));
          if (positions.length < 2) continue;
          const rows = [...new Set(positions.map(index => Math.floor(index / width) - rowOffset))];
          const columns = [...new Set(positions.map(index => index % width - columnOffset))];
          if (rows.length === 1) {
            const row = units.find(([label]) => label === `${grid} row ${rows[0] + 1}`)[1];
            const changes = row.filter(index => !box.includes(index) && notes[index]?.has(digit)).map(index => ({ index, digit }));
            if (eliminate("Pointing", changes)) return true;
          }
          if (columns.length === 1) {
            const column = units.find(([label]) => label === `${grid} column ${columns[0] + 1}`)[1];
            const changes = column.filter(index => !box.includes(index) && notes[index]?.has(digit)).map(index => ({ index, digit }));
            if (eliminate("Pointing", changes)) return true;
          }
        }
      }
      for (const axis of ["row", "column"]) for (let number = 0; number < 9; number += 1) for (const digit of digits) {
        const house = units.find(([label]) => label === `${grid} ${axis} ${number + 1}`)[1];
        const positions = house.filter(index => notes[index]?.has(digit));
        if (positions.length < 2) continue;
        const boxRows = [...new Set(positions.map(index => Math.floor((Math.floor(index / width) - rowOffset) / 3)))];
        const boxColumns = [...new Set(positions.map(index => Math.floor((index % width - columnOffset) / 3)))];
        if (boxRows.length !== 1 || boxColumns.length !== 1) continue;
        const box = units.find(([label]) => label === `${grid} house ${boxRows[0] + 1},${boxColumns[0] + 1}`)[1];
        const changes = box.filter(index => !house.includes(index) && notes[index]?.has(digit)).map(index => ({ index, digit }));
        if (eliminate("Claiming", changes)) return true;
      }
    }
    return false;
  }
  function basicFish() {
    const names = { 2: "X-Wing", 3: "Swordfish", 4: "Jellyfish" };
    for (const [, rowOffset, columnOffset] of grids) for (const digit of digits) for (const size of [2, 3, 4]) for (const byRows of [true, false]) {
      const patterns = [];
      for (let base = 0; base < 9; base += 1) {
        const covers = Array.from({ length: 9 }, (_, cover) => cover).filter(cover => {
          const row = byRows ? base : cover, column = byRows ? cover : base;
          return notes[(rowOffset + row) * width + columnOffset + column]?.has(digit);
        });
        if (covers.length >= 2 && covers.length <= size) patterns.push({ base, covers });
      }
      for (const group of combinations(patterns, size)) {
        const coverSet = new Set(group.flatMap(pattern => pattern.covers));
        if (coverSet.size !== size) continue;
        const bases = new Set(group.map(pattern => pattern.base)), changes = [];
        for (const cover of coverSet) for (let base = 0; base < 9; base += 1) {
          if (bases.has(base)) continue;
            const row = byRows ? base : cover, column = byRows ? cover : base, index = (rowOffset + row) * width + columnOffset + column;
          if (notes[index]?.has(digit)) changes.push({ index, digit });
        }
        if (eliminate(names[size], changes)) return true;
      }
    }
    return false;
  }
  function skyscraper() {
    for (const [, rowOffset, columnOffset] of grids) for (const digit of digits) for (const byRows of [true, false]) {
      const pairs = [];
      for (let unit = 0; unit < 9; unit += 1) {
        const positions = Array.from({ length: 9 }, (_, position) => position).filter(position => {
          const row = byRows ? unit : position, column = byRows ? position : unit;
          return notes[(rowOffset + row) * width + columnOffset + column]?.has(digit);
        });
        if (positions.length === 2) pairs.push({ unit, positions });
      }
      for (const first of pairs) for (const second of pairs) {
        if (first.unit >= second.unit) continue;
        const shared = first.positions.filter(position => second.positions.includes(position));
        if (shared.length !== 1) continue;
        const cellFor = (unit, position) => {
          const row = byRows ? unit : position, column = byRows ? position : unit;
          return (rowOffset + row) * width + columnOffset + column;
        };
        const roofs = [cellFor(first.unit, first.positions.find(position => position !== shared[0])), cellFor(second.unit, second.positions.find(position => position !== shared[0]))];
        const pattern = [cellFor(first.unit, shared[0]), cellFor(second.unit, shared[0]), ...roofs];
        const changes = active.filter(index => !pattern.includes(index) && notes[index]?.has(digit) && peersFor(index).includes(roofs[0]) && peersFor(index).includes(roofs[1])).map(index => ({ index, digit }));
        if (eliminate("Skyscraper", changes)) return true;
      }
    }
    return false;
  }
  function twoStringKite() {
    for (const [, rowOffset, columnOffset] of grids) for (const digit of digits) {
      const rowPairs = [], columnPairs = [];
      for (let row = 0; row < 9; row += 1) {
        const columns = Array.from({ length: 9 }, (_, column) => column).filter(column => notes[(rowOffset + row) * width + columnOffset + column]?.has(digit));
        if (columns.length === 2) rowPairs.push({ row, columns });
      }
      for (let column = 0; column < 9; column += 1) {
        const rows = Array.from({ length: 9 }, (_, row) => row).filter(row => notes[(rowOffset + row) * width + columnOffset + column]?.has(digit));
        if (rows.length === 2) columnPairs.push({ column, rows });
      }
      for (const rowPair of rowPairs) for (const columnPair of columnPairs) for (const rowColumn of rowPair.columns) for (const columnRow of columnPair.rows) {
        if (Math.floor(rowPair.row / 3) !== Math.floor(columnRow / 3) || Math.floor(rowColumn / 3) !== Math.floor(columnPair.column / 3)) continue;
        const baseA = (rowOffset + rowPair.row) * width + columnOffset + rowColumn;
        const baseB = (rowOffset + columnRow) * width + columnOffset + columnPair.column;
        if (baseA === baseB) continue;
        const roofA = (rowOffset + rowPair.row) * width + columnOffset + rowPair.columns.find(column => column !== rowColumn);
        const roofB = (rowOffset + columnPair.rows.find(row => row !== columnRow)) * width + columnOffset + columnPair.column;
        const changes = active.filter(index => index !== roofA && index !== roofB && notes[index]?.has(digit) && peersFor(index).includes(roofA) && peersFor(index).includes(roofB)).map(index => ({ index, digit }));
        if (eliminate("2-String Kite", changes)) return true;
      }
    }
    return false;
  }
  function xyWing() {
    for (const pivot of active) {
      if (notes[pivot]?.size !== 2) continue;
      const [first, second] = [...notes[pivot]];
      for (const [pivotDigit, otherDigit] of [[first, second], [second, first]]) for (const wingA of peersFor(pivot).filter(index => notes[index]?.size === 2 && notes[index].has(pivotDigit))) {
        const shared = [...notes[wingA]].find(digit => digit !== pivotDigit);
        if (!shared || shared === otherDigit) continue;
        for (const wingB of peersFor(pivot)) {
          if (wingB === wingA || notes[wingB]?.size !== 2 || !notes[wingB].has(otherDigit) || !notes[wingB].has(shared)) continue;
          const changes = active.filter(index => index !== pivot && index !== wingA && index !== wingB && notes[index]?.has(shared) && peersFor(index).includes(wingA) && peersFor(index).includes(wingB)).map(index => ({ index, digit: shared }));
          if (eliminate("XY-Wing", changes)) return true;
        }
      }
    }
    return false;
  }
  function xyzWing() {
    for (const pivot of active) {
      if (notes[pivot]?.size !== 3) continue;
      const pivotDigits = [...notes[pivot]];
      for (const shared of pivotDigits) {
        const [first, second] = pivotDigits.filter(digit => digit !== shared);
        for (const wingA of peersFor(pivot).filter(index => notes[index]?.size === 2 && notes[index].has(first) && notes[index].has(shared))) for (const wingB of peersFor(pivot)) {
          if (wingB === wingA || notes[wingB]?.size !== 2 || !notes[wingB].has(second) || !notes[wingB].has(shared)) continue;
          const changes = active.filter(index => index !== pivot && index !== wingA && index !== wingB && notes[index]?.has(shared) && peersFor(index).includes(pivot) && peersFor(index).includes(wingA) && peersFor(index).includes(wingB)).map(index => ({ index, digit: shared }));
          if (eliminate("XYZ-Wing", changes)) return true;
        }
      }
    }
    return false;
  }
  function wWing() {
    for (let left = 0; left < active.length; left += 1) for (let right = left + 1; right < active.length; right += 1) {
      const wingA = active[left], wingB = active[right], peersA = peersFor(wingA), peersB = peersFor(wingB);
      if (notes[wingA]?.size !== 2 || notes[wingB]?.size !== 2 || peersA.includes(wingB)) continue;
      const pairA = [...notes[wingA]].sort((a, b) => a - b), pairB = [...notes[wingB]].sort((a, b) => a - b);
      if (pairA.join() !== pairB.join()) continue;
      for (const bridge of pairA) {
        const target = pairA.find(digit => digit !== bridge);
        for (const [, house] of units) {
          const strong = house.filter(index => notes[index]?.has(bridge));
          if (strong.length !== 2 || !((peersA.includes(strong[0]) && peersB.includes(strong[1])) || (peersA.includes(strong[1]) && peersB.includes(strong[0])))) continue;
          const changes = active.filter(index => index !== wingA && index !== wingB && notes[index]?.has(target) && peersFor(index).includes(wingA) && peersFor(index).includes(wingB)).map(index => ({ index, digit: target }));
          if (eliminate("W-Wing", changes)) return true;
        }
      }
    }
    return false;
  }
  function remotePairs() {
    const result = findRemotePairs(notes, peersFor);
    if (!result) return false;
    return eliminate("Remote Pairs", result.eliminations);
  }
  function phistomefelRing() {
    const result = findPhistomefelRing(working, notes, grids.map(([, rowOffset, columnOffset]) => [rowOffset, columnOffset]), width);
    if (!result) return false;
    return eliminate("Phistomefel Ring", result.eliminations);
  }

  while (active.some(index => !working[index])) {
    if (fullHouse() || nakedSingle() || hiddenSingle() || nakedSubset(2) || hiddenSubset(2) || intersections() || nakedSubset(3) || hiddenSubset(3) || nakedSubset(4) || hiddenSubset(4) || basicFish() || skyscraper() || twoStringKite() || wWing() || xyWing() || xyzWing() || remotePairs() || phistomefelRing()) continue;
    const index = active.filter(cell => !working[cell]).sort((left, right) => candidatesFor(left).length - candidatesFor(right).length)[0];
    place("Trial and error", index, solution[index]);
  }

  const scores = { "Full House": 4, "Naked Single": 4, "Hidden Single": 14, "Pointing": 50, "Claiming": 50, "Naked Pair": 60, "Naked Triple": 80, "Hidden Pair": 70, "Hidden Triple": 100, "Naked Quad": 120, "Hidden Quad": 150, "X-Wing": 140, "Swordfish": 150, "Jellyfish": 160, "Skyscraper": 130, "2-String Kite": 150, "W-Wing": 150, "XY-Wing": 160, "XYZ-Wing": 180, "Remote Pairs": 200, "Phistomefel Ring": 200, "Trial and error": 10000 };
  const levels = { "Full House": "Beginner", "Naked Single": "Beginner", "Hidden Single": "Beginner", "Pointing": "Medium", "Claiming": "Medium", "Naked Pair": "Medium", "Naked Triple": "Medium", "Hidden Pair": "Medium", "Hidden Triple": "Medium", "Naked Quad": "Hard", "Hidden Quad": "Hard", "X-Wing": "Hard", "Swordfish": "Hard", "Jellyfish": "Hard", "Skyscraper": "Hard", "2-String Kite": "Hard", "W-Wing": "Hard", "XY-Wing": "Hard", "XYZ-Wing": "Hard", "Remote Pairs": "Hard", "Phistomefel Ring": "Hard", "Trial and error": "Extreme" };
  const order = ["Beginner", "Easy", "Medium", "Tricky", "Hard", "Unfair", "Extreme", "Nightmare"];
  const caps = { Beginner: 400, Easy: 800, Medium: 1000, Tricky: 1150, Hard: 1600, Unfair: 1800, Extreme: 3000, Nightmare: Number.MAX_SAFE_INTEGER };
  let score = 0, rating = "Beginner", hardSteps = 0;
  steps.forEach(technique => {
    const level = levels[technique] || "Nightmare";
    const floor = level === "Hard" ? "Tricky" : level;
    score += scores[technique] || 0;
    if (order.indexOf(floor) > order.indexOf(rating)) rating = floor;
    if (level === "Hard") hardSteps += 1;
  });
  if (hardSteps >= 2 && order.indexOf("Hard") > order.indexOf(rating)) rating = "Hard";
  while (order.indexOf(rating) < order.length - 1 && score > caps[rating]) rating = order[order.indexOf(rating) + 1];
  return { rating, score };
}
