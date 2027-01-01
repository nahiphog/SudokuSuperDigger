const DIAG = new Set([0, 10, 20, 30, 40, 50, 60, 70, 80, 8, 16, 24, 32, 40, 48, 56, 64, 72]);
const DOUBLE = new Set([
  1, 11, 21, 31, 41, 51, 61, 71,
  9, 19, 29, 39, 49, 59, 69, 79,
  63, 55, 47, 39, 31, 23, 15, 7,
  73, 65, 57, 49, 41, 33, 25, 17,
]);
const HASHTAG = new Set([
  18, 19, 20, 30, 31, 32, 42, 43, 44,
  36, 37, 38, 48, 49, 50, 60, 61, 62,
  4, 13, 22, 30, 39, 48, 56, 65, 74,
  6, 15, 24, 32, 41, 50, 58, 67, 76,
]);
const WINDOKU = new Set([
  10, 11, 12, 19, 20, 21, 28, 29, 30,
  14, 15, 16, 23, 24, 25, 32, 33, 34,
  46, 47, 48, 55, 56, 57, 64, 65, 66,
  50, 51, 52, 59, 60, 61, 68, 69, 70,
]);

export function markKind(variant) {
  if (variant === "diagonal" || variant === "anti" || variant === "one-of-each") return "diagonals";
  if (variant === "double-diagonal") return "double";
  if (variant === "hashtag") return "hashtag";
  if (variant === "windoku" || variant === "anti-windoku") return "windoku";
  return "";
}

function markClass(kind, index) {
  if (kind === "diagonals" && DIAG.has(index)) return "marked";
  if (kind === "double" && DOUBLE.has(index)) return "marked-double";
  if (kind === "hashtag" && HASHTAG.has(index)) return "marked-hashtag";
  if (kind === "windoku" && WINDOKU.has(index)) return "marked-window";
  return "";
}

function markFill(kind, index) {
  if (kind === "diagonals" && DIAG.has(index)) return "#f7f1e4";
  if (kind === "double" && DOUBLE.has(index)) return "#eceae6";
  if (kind === "hashtag" && HASHTAG.has(index)) return "#eef3f4";
  if (kind === "windoku" && WINDOKU.has(index)) return "#e7eef2";
  return "";
}

function gattaiActive(index) {
  const row = (index / 12) | 0;
  const column = index % 12;
  return (row < 9 && column < 9) || (row >= 3 && column >= 3);
}

function gattaiOverlap(index) {
  const row = (index / 12) | 0;
  const column = index % 12;
  return row >= 3 && row <= 8 && column >= 3 && column <= 8;
}

function decorateGattaiCell(cell, index) {
  const row = (index / 12) | 0;
  const column = index % 12;
  if (!gattaiActive(index)) {
    cell.classList.add("inactive");
    return;
  }
  if (gattaiOverlap(index)) cell.classList.add("overlap");
  const right = column === 11 || !gattaiActive(index + 1);
  const down = row === 11 || !gattaiActive(index + 12);
  const left = column === 0 || !gattaiActive(index - 1);
  const up = row === 0 || !gattaiActive(index - 12);
  if (right || column % 3 === 2) cell.classList.add("edge-right");
  if (down || row % 3 === 2) cell.classList.add("edge-bottom");
  if (left) cell.classList.add("edge-left");
  if (up) cell.classList.add("edge-top");
}

export function renderGattaiPuzzleGrid(gridEl, puzzle) {
  gridEl.replaceChildren();
  gridEl.classList.add("gattai");
  for (let i = 0; i < 144; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    decorateGattaiCell(cell, i);
    if (puzzle[i]) {
      cell.textContent = String(puzzle[i]);
      cell.classList.add("given");
    }
    gridEl.appendChild(cell);
  }
}

export function renderGattaiSolutionGrid(gridEl, puzzle, solution) {
  gridEl.replaceChildren();
  gridEl.classList.add("gattai");
  for (let i = 0; i < 144; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    decorateGattaiCell(cell, i);
    if (gattaiActive(i)) {
      cell.textContent = String(solution[i]);
      cell.classList.add(puzzle[i] ? "given" : "filled");
    }
    gridEl.appendChild(cell);
  }
}

function decorateClassic16Cell(cell, index) {
  const row = (index / 16) | 0;
  const column = index % 16;
  if (column === 0) cell.classList.add("edge-left");
  if (column === 15 || column % 4 === 3) cell.classList.add("edge-right");
  if (row === 0) cell.classList.add("edge-top");
  if (row === 15 || row % 4 === 3) cell.classList.add("edge-bottom");
}

export function renderClassic16PuzzleGrid(gridEl, puzzle) {
  gridEl.replaceChildren();
  gridEl.classList.remove("gattai", "rectangle");
  gridEl.classList.add("classic16");
  for (let i = 0; i < 256; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    decorateClassic16Cell(cell, i);
    if (puzzle[i]) {
      cell.textContent = String(puzzle[i]);
      cell.classList.add("given");
    }
    gridEl.appendChild(cell);
  }
}

export function renderClassic16SolutionGrid(gridEl, puzzle, solution) {
  gridEl.replaceChildren();
  gridEl.classList.remove("gattai", "rectangle");
  gridEl.classList.add("classic16");
  for (let i = 0; i < 256; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    decorateClassic16Cell(cell, i);
    cell.textContent = String(solution[i]);
    cell.classList.add(puzzle[i] ? "given" : "filled");
    gridEl.appendChild(cell);
  }
}

function extendedBlack(index) {
  const row = (index / 12) | 0;
  const column = index % 12;
  const br = (row / 3) | 0;
  const bc = (column / 3) | 0;
  return (br === 0 && bc === 3) || (br === 1 && bc === 1) || (br === 2 && bc === 2) || (br === 3 && bc === 0);
}

function decorateExtendedCell(cell, index) {
  const row = (index / 12) | 0;
  const column = index % 12;
  if (extendedBlack(index)) {
    cell.classList.add("blocked");
    return;
  }
  const right = column === 11 || extendedBlack(index + 1);
  const down = row === 11 || extendedBlack(index + 12);
  const left = column === 0 || extendedBlack(index - 1);
  const up = row === 0 || extendedBlack(index - 12);
  if (right || column % 3 === 2) cell.classList.add("edge-right");
  if (down || row % 3 === 2) cell.classList.add("edge-bottom");
  if (left) cell.classList.add("edge-left");
  if (up) cell.classList.add("edge-top");
}

function eitherOrAnchor(index) {
  if (index < 72) {
    const row = (index / 8) | 0;
    const column = index % 8;
    return { cell: row * 9 + column, kind: "h" };
  }
  const rest = index - 72;
  const column = (rest / 8) | 0;
  const row = rest % 8;
  return { cell: row * 9 + column, kind: "v" };
}

function addEitherOrBadges(gridEl, puzzle, selected, editable) {
  const cells = gridEl.querySelectorAll(".cell");
  for (let i = 0; i < 144; i++) {
    if (!editable && !puzzle[i]) continue;
    const { cell, kind } = eitherOrAnchor(i);
    const badge = document.createElement("span");
    badge.className = `border-clue ${kind === "h" ? "border-h" : "border-v"}`;
    badge.dataset.index = String(i);
    badge.setAttribute("role", "gridcell");
    if (puzzle[i]) {
      badge.textContent = String(puzzle[i]);
      badge.classList.add("given");
    } else {
      badge.classList.add("empty");
    }
    if (editable && i === selected) badge.classList.add("selected");
    cells[cell].appendChild(badge);
  }
}

export function renderEitherOrPuzzleGrid(gridEl, puzzle) {
  gridEl.replaceChildren();
  gridEl.classList.remove("gattai", "rectangle", "classic16", "extended");
  gridEl.classList.add("either-or");
  for (let i = 0; i < 81; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    gridEl.appendChild(cell);
  }
  addEitherOrBadges(gridEl, puzzle, -1, false);
}

export function renderEitherOrSolutionGrid(gridEl, puzzle, solution) {
  gridEl.replaceChildren();
  gridEl.classList.remove("gattai", "rectangle", "classic16", "extended");
  gridEl.classList.add("either-or");
  for (let i = 0; i < 81; i++) {
    const cell = document.createElement("div");
    cell.className = "cell filled";
    cell.setAttribute("role", "gridcell");
    cell.textContent = String(solution[i]);
    gridEl.appendChild(cell);
  }
  addEitherOrBadges(gridEl, puzzle, -1, false);
}

export function renderExtendedPuzzleGrid(gridEl, puzzle) {
  gridEl.replaceChildren();
  gridEl.classList.remove("gattai", "rectangle", "classic16", "either-or");
  gridEl.classList.add("extended");
  for (let i = 0; i < 144; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    decorateExtendedCell(cell, i);
    if (!extendedBlack(i) && puzzle[i]) {
      cell.textContent = String(puzzle[i]);
      cell.classList.add("given");
    }
    gridEl.appendChild(cell);
  }
}

export function renderExtendedSolutionGrid(gridEl, puzzle, solution) {
  gridEl.replaceChildren();
  gridEl.classList.remove("gattai", "rectangle", "classic16", "either-or");
  gridEl.classList.add("extended");
  for (let i = 0; i < 144; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    decorateExtendedCell(cell, i);
    if (!extendedBlack(i)) {
      cell.textContent = String(solution[i]);
      cell.classList.add(puzzle[i] ? "given" : "filled");
    }
    gridEl.appendChild(cell);
  }
}

function fillNineGrid(gridEl, values, offset, puzzle, solutionMode) {
  gridEl.classList.remove("gattai", "rectangle", "classic16", "either-or", "extended");
  gridEl.replaceChildren();
  for (let i = 0; i < 81; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    const index = offset + i;
    if (solutionMode) {
      cell.textContent = String(values[index]);
      cell.classList.add(puzzle[index] ? "given" : "filled");
    } else if (values[index]) {
      cell.textContent = String(values[index]);
      cell.classList.add("given");
    }
    gridEl.appendChild(cell);
  }
}

export function renderDisjointPuzzleGrid(gridEl, puzzle, offset) {
  fillNineGrid(gridEl, puzzle, offset, puzzle, false);
}

export function renderDisjointSolutionGrid(gridEl, puzzle, solution, offset) {
  fillNineGrid(gridEl, solution, offset, puzzle, true);
}

function intersectionLabel(value) {
  return value ? String(value) : "";
}

function fillIntersectionGrid(gridEl, puzzle, solution, selected) {
  gridEl.classList.remove("gattai", "rectangle", "classic16", "either-or", "extended");
  gridEl.classList.add("intersection");
  gridEl.replaceChildren();
  for (let i = 0; i < 81; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.dataset.index = String(i);
    cell.setAttribute("role", "gridcell");
    if (puzzle[i]) {
      const label = document.createElement("span");
      label.className = "intersection-clue";
      label.textContent = intersectionLabel(puzzle[i]);
      cell.appendChild(label);
    }
    if (solution) {
      cell.appendChild(document.createTextNode(String(solution[i])));
      cell.classList.add("filled");
    }
    if (selected === i) cell.classList.add("selected");
    gridEl.appendChild(cell);
  }
}

export function renderIntersectionPuzzleGrid(gridEl, puzzle) {
  fillIntersectionGrid(gridEl, puzzle, null, -1);
}

export function renderIntersectionSolutionGrid(gridEl, puzzle, solution) {
  fillIntersectionGrid(gridEl, puzzle, solution, -1);
}

function pencilmarkLabel(mask) {
  let text = "";
  for (let digit = 1; digit <= 9; digit++) if (mask & (1 << (digit - 1))) text += String(digit);
  return text;
}

function fillPencilmarkGrid(gridEl, puzzle, solution, selected) {
  gridEl.classList.remove("gattai", "rectangle", "classic16", "either-or", "extended");
  gridEl.classList.add("intersection", "pencilmark");
  gridEl.replaceChildren();
  for (let i = 0; i < 81; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.dataset.index = String(i);
    cell.setAttribute("role", "gridcell");
    if (puzzle[i]) {
      const label = document.createElement("span");
      label.className = "intersection-clue";
      label.textContent = pencilmarkLabel(puzzle[i]);
      cell.appendChild(label);
    }
    if (solution) {
      cell.appendChild(document.createTextNode(String(solution[i])));
      cell.classList.add("filled");
    }
    if (selected === i) cell.classList.add("selected");
    gridEl.appendChild(cell);
  }
}

export function renderPencilmarkPuzzleGrid(gridEl, puzzle) {
  fillPencilmarkGrid(gridEl, puzzle, null, -1);
}

function edgesClueLabel(value) {
  return value >= 0 ? String(value) : "";
}

function fillEdgesBoard(gridEl, puzzle, solution, variant, selected, editable) {
  const four = variant === "skyscraper" || variant === "x-sums" || variant === "sum-before-nine";
  gridEl.classList.remove("gattai", "rectangle", "classic16", "either-or", "extended", "intersection", "pencilmark");
  gridEl.classList.add("edges");
  gridEl.replaceChildren();
  const board = document.createElement("div");
  board.className = four ? "edges-board" : "edges-board two-sided";

  const clueCell = (index, value) => {
    const clue = document.createElement("span");
    clue.className = "edges-clue";
    clue.dataset.index = String(81 + index);
    clue.setAttribute("role", "gridcell");
    clue.textContent = edgesClueLabel(value);
    if (editable && selected === 81 + index) clue.classList.add("selected");
    if (editable) clue.classList.add("editable");
    return clue;
  };

  const top = document.createElement("div");
  top.className = "edges-top";
  top.appendChild(document.createElement("span"));
  for (let i = 0; i < 9; i++) top.appendChild(clueCell(9 + i, puzzle.clues[9 + i]));
  if (four) top.appendChild(document.createElement("span"));
  board.appendChild(top);

  const mid = document.createElement("div");
  mid.className = "edges-mid";
  const left = document.createElement("div");
  left.className = "edges-side";
  for (let i = 0; i < 9; i++) left.appendChild(clueCell(i, puzzle.clues[i]));
  mid.appendChild(left);

  const grid = document.createElement("div");
  grid.className = "grid";
  for (let i = 0; i < 81; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.dataset.index = String(i);
    cell.setAttribute("role", "gridcell");
    if (solution) {
      cell.textContent = String(solution[i]);
      cell.classList.add(puzzle.grid[i] ? "given" : "filled");
    } else if (puzzle.grid[i]) {
      cell.textContent = String(puzzle.grid[i]);
      cell.classList.add("given");
    }
    if (editable && selected === i) cell.classList.add("selected");
    grid.appendChild(cell);
  }
  mid.appendChild(grid);

  if (four) {
    const right = document.createElement("div");
    right.className = "edges-side";
    for (let i = 0; i < 9; i++) right.appendChild(clueCell(18 + i, puzzle.clues[18 + i]));
    mid.appendChild(right);
  }
  board.appendChild(mid);

  if (four) {
    const bottom = document.createElement("div");
    bottom.className = "edges-bottom";
    bottom.appendChild(document.createElement("span"));
    for (let i = 0; i < 9; i++) bottom.appendChild(clueCell(27 + i, puzzle.clues[27 + i]));
    bottom.appendChild(document.createElement("span"));
    board.appendChild(bottom);
  }
  gridEl.appendChild(board);
}

export function renderEdgesPuzzleGrid(gridEl, puzzle, variant) {
  fillEdgesBoard(gridEl, puzzle, null, variant, -1, false);
}

export function renderEdgesSolutionGrid(gridEl, puzzle, solution, variant) {
  fillEdgesBoard(gridEl, puzzle, solution, variant, -1, false);
}

export function renderEdgesSeedGrid(gridEl, puzzle, variant, selected) {
  fillEdgesBoard(gridEl, puzzle, null, variant, selected, true);
}

export function renderPencilmarkSolutionGrid(gridEl, puzzle, solution) {
  fillPencilmarkGrid(gridEl, puzzle, solution, -1);
}

export function renderSeedGrid(gridEl, puzzle, variant, selected) {
  const slide = variant === "gattai";
  const rect = variant === "gattai-rectangle";
  const wide = variant === "classic-16";
  const eitherOr = variant === "either-or";
  const extended = variant === "extended";
  const disjoint = variant === "disjoint-grids";
  const intersection = variant === "intersection_sum" || variant === "intersection_product" || variant === "intersection_pencilmark";
  const pencilmark = variant === "pencilmark" || variant === "pencilmark-2" || variant === "pencilmark-3";
  const marked = markKind(variant);
  gridEl.classList.toggle("gattai", slide || rect);
  gridEl.classList.toggle("rectangle", rect);
  gridEl.classList.toggle("classic16", wide);
  gridEl.classList.toggle("either-or", eitherOr);
  gridEl.classList.toggle("extended", extended);
  gridEl.classList.toggle("intersection", intersection || pencilmark);
  gridEl.classList.toggle("pencilmark", pencilmark);
  gridEl.classList.toggle("edges", variant === "sandwich" || variant === "edge-difference" || variant === "skyscraper" || variant === "x-sums" || variant === "sum-before-nine");
  gridEl.classList.toggle("seed-pair", disjoint);
  gridEl.classList.toggle("grid", !disjoint);
  gridEl.replaceChildren();
  if (disjoint) {
    for (const [label, offset] of [["Starting Grid A", 0], ["Starting Grid B", 81]]) {
      const wrap = document.createElement("div");
      wrap.className = "seed-pair-board";
      const caption = document.createElement("p");
      caption.className = "pair-caption";
      caption.textContent = label;
      const grid = document.createElement("div");
      grid.className = "grid";
      for (let i = 0; i < 81; i++) {
        const cell = document.createElement("div");
        cell.className = "cell";
        const index = offset + i;
        cell.dataset.index = String(index);
        cell.setAttribute("role", "gridcell");
        if (puzzle[index]) {
          cell.textContent = String(puzzle[index]);
          cell.classList.add("given");
        }
        if (index === selected) cell.classList.add("selected");
        grid.appendChild(cell);
      }
      wrap.append(caption, grid);
      gridEl.appendChild(wrap);
    }
    return;
  }
  if (intersection) {
    fillIntersectionGrid(gridEl, puzzle, null, selected);
    return;
  }
  if (pencilmark) {
    fillPencilmarkGrid(gridEl, puzzle, null, selected);
    return;
  }
  if (variant === "sandwich" || variant === "edge-difference" || variant === "skyscraper" || variant === "x-sums" || variant === "sum-before-nine") {
    renderEdgesSeedGrid(gridEl, puzzle, variant, selected);
    return;
  }
  if (eitherOr) {
    for (let i = 0; i < 81; i++) {
      const cell = document.createElement("div");
      cell.className = "cell";
      cell.setAttribute("role", "gridcell");
      gridEl.appendChild(cell);
    }
    addEitherOrBadges(gridEl, puzzle, selected, true);
    return;
  }
  const length = slide || extended ? 144 : rect ? 108 : wide ? 256 : 81;
  for (let i = 0; i < length; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.dataset.index = String(i);
    cell.setAttribute("role", "gridcell");
    if (slide) decorateGattaiCell(cell, i);
    else if (rect) decorateRectCell(cell, i);
    else if (wide) decorateClassic16Cell(cell, i);
    else if (extended) decorateExtendedCell(cell, i);
    else {
      const mark = markClass(marked, i);
      if (mark) cell.classList.add(mark);
    }
    const active = extended ? !extendedBlack(i) : !slide || gattaiActive(i);
    if (!active) {
      cell.setAttribute("aria-disabled", "true");
    } else if (puzzle[i]) {
      cell.textContent = String(puzzle[i]);
      cell.classList.add("given");
    }
    if (active && i === selected) cell.classList.add("selected");
    gridEl.appendChild(cell);
  }
}

export function renderPuzzleGrid(gridEl, puzzle, marked) {
  gridEl.classList.remove("gattai", "rectangle", "classic16", "either-or", "extended", "intersection", "pencilmark", "edges");
  gridEl.replaceChildren();
  for (let i = 0; i < 81; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    const mark = markClass(marked, i);
    if (mark) cell.classList.add(mark);
    if (puzzle[i]) {
      cell.textContent = String(puzzle[i]);
      cell.classList.add("given");
    }
    gridEl.appendChild(cell);
  }
}

export function renderSolutionGrid(gridEl, puzzle, solution, marked) {
  gridEl.classList.remove("gattai", "rectangle", "classic16", "either-or", "extended", "intersection", "pencilmark", "edges");
  gridEl.replaceChildren();
  for (let i = 0; i < 81; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    const mark = markClass(marked, i);
    if (mark) cell.classList.add(mark);
    cell.textContent = String(solution[i]);
    cell.classList.add(puzzle[i] ? "given" : "filled");
    gridEl.appendChild(cell);
  }
}

function drawGrid(ctx, puzzle, solution, marked, originX, originY, size) {
  const cell = size / 9;
  ctx.fillStyle = "#ffffff";
  ctx.fillRect(originX, originY, size, size);
  ctx.strokeStyle = "#1d1914";
  ctx.lineWidth = 3;
  ctx.strokeRect(originX + 1.5, originY + 1.5, size - 3, size - 3);

  for (let i = 0; i < 81; i++) {
    const r = (i / 9) | 0;
    const c = i % 9;
    const x = originX + c * cell;
    const y = originY + r * cell;
    const fill = markFill(marked, i);
    if (fill) {
      ctx.fillStyle = fill;
      ctx.fillRect(x, y, cell, cell);
    }
    ctx.strokeStyle = c % 3 === 2 && c !== 8 ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = c % 3 === 2 && c !== 8 ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x + cell, y);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    ctx.strokeStyle = r % 3 === 2 && r !== 8 ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = r % 3 === 2 && r !== 8 ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x, y + cell);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();

    const given = puzzle[i];
    const digit = solution ? solution[i] : given;
    if (!digit) continue;
    ctx.fillStyle = solution && !given ? "#1d4ed8" : "#1d1914";
    ctx.font = `${solution && !given ? 500 : 700} ${Math.round(cell * 0.52)}px "Avenir Next", "Segoe UI", sans-serif`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText(String(digit), x + cell / 2, y + cell / 2 + 1);
  }
}

function drawGattaiGrid(ctx, puzzle, solution, originX, originY, size) {
  const cell = size / 12;
  for (let i = 0; i < 144; i++) {
    if (!gattaiActive(i)) continue;
    const r = (i / 12) | 0;
    const c = i % 12;
    const x = originX + c * cell;
    const y = originY + r * cell;
    ctx.fillStyle = gattaiOverlap(i) ? "#f4efe4" : "#ffffff";
    ctx.fillRect(x, y, cell, cell);
    const right = c === 11 || !gattaiActive(i + 1) || c % 3 === 2;
    const down = r === 11 || !gattaiActive(i + 12) || r % 3 === 2;
    const left = c === 0 || !gattaiActive(i - 1);
    const up = r === 0 || !gattaiActive(i - 12);
    ctx.strokeStyle = "#1d1914";
    ctx.lineWidth = 2.5;
    ctx.beginPath();
    if (left) {
      ctx.moveTo(x, y);
      ctx.lineTo(x, y + cell);
    }
    if (up) {
      ctx.moveTo(x, y);
      ctx.lineTo(x + cell, y);
    }
    ctx.stroke();
    ctx.strokeStyle = right ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = right ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x + cell, y);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    ctx.strokeStyle = down ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = down ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x, y + cell);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    const given = puzzle[i];
    const digit = solution ? solution[i] : given;
    if (!digit) continue;
    ctx.fillStyle = solution && !given ? "#1d4ed8" : "#1d1914";
    ctx.font = `${solution && !given ? 500 : 700} ${Math.round(cell * 0.52)}px "Avenir Next", "Segoe UI", sans-serif`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText(String(digit), x + cell / 2, y + cell / 2 + 1);
  }
}

function drawCaption(ctx, text, x, y, width) {
  ctx.fillStyle = "#1d1914";
  ctx.font = `600 22px "Avenir Next", "Segoe UI", sans-serif`;
  ctx.textAlign = "center";
  ctx.textBaseline = "middle";
  ctx.fillText(text, x + width / 2, y);
}

export function gattaiPngBlob(puzzle, solution, title = "Gattai slide") {
  const size = 480;
  const pad = 24;
  const gap = 28;
  const header = 36;
  const canvas = document.createElement("canvas");
  canvas.width = pad * 2 + size * 2 + gap;
  canvas.height = pad * 2 + header + size;
  const ctx = canvas.getContext("2d");
  ctx.fillStyle = "#fffdf8";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  drawCaption(ctx, `${title} puzzle`, pad, pad + 12, size);
  drawCaption(ctx, `${title} solution`, pad + size + gap, pad + 12, size);
  drawGattaiGrid(ctx, puzzle, null, pad, pad + header, size);
  drawGattaiGrid(ctx, puzzle, solution, pad + size + gap, pad + header, size);
  return new Promise((resolve, reject) => {
    canvas.toBlob((blob) => {
      if (blob) resolve(blob);
      else reject(new Error("Could not render the grid image"));
    }, "image/png");
  });
}

export function gridPngBlob(puzzle, solution, marked) {
  const size = 540;
  const pad = 24;
  const canvas = document.createElement("canvas");
  canvas.width = size + pad * 2;
  canvas.height = size + pad * 2;
  const ctx = canvas.getContext("2d");
  ctx.fillStyle = "#fffdf8";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  drawGrid(ctx, puzzle, solution || null, marked, pad, pad, size);
  return new Promise((resolve, reject) => {
    canvas.toBlob((blob) => {
      if (blob) resolve(blob);
      else reject(new Error("Could not render the grid image"));
    }, "image/png");
  });
}

function downloadBlob(blob, filename) {
  const url = URL.createObjectURL(blob);
  const link = document.createElement("a");
  link.href = url;
  link.download = filename;
  document.body.appendChild(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

export async function copyText(text) {
  await navigator.clipboard.writeText(text);
}

function decorateRectCell(cell, index) {
  const row = (index / 9) | 0;
  const column = index % 9;
  if (row >= 3 && row <= 8) cell.classList.add("overlap");
  if (column === 0) cell.classList.add("edge-left");
  if (column === 8 || column % 3 === 2) cell.classList.add("edge-right");
  if (row === 0) cell.classList.add("edge-top");
  if (row === 11 || row % 3 === 2) cell.classList.add("edge-bottom");
}

export function renderRectPuzzleGrid(gridEl, puzzle) {
  gridEl.replaceChildren();
  gridEl.classList.add("gattai", "rectangle");
  for (let i = 0; i < 108; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    decorateRectCell(cell, i);
    if (puzzle[i]) {
      cell.textContent = String(puzzle[i]);
      cell.classList.add("given");
    }
    gridEl.appendChild(cell);
  }
}

export function renderRectSolutionGrid(gridEl, puzzle, solution) {
  gridEl.replaceChildren();
  gridEl.classList.add("gattai", "rectangle");
  for (let i = 0; i < 108; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    decorateRectCell(cell, i);
    cell.textContent = String(solution[i]);
    cell.classList.add(puzzle[i] ? "given" : "filled");
    gridEl.appendChild(cell);
  }
}

function drawRectGrid(ctx, puzzle, solution, originX, originY, size) {
  const cell = size / 9;
  const height = cell * 12;
  for (let i = 0; i < 108; i++) {
    const r = (i / 9) | 0;
    const c = i % 9;
    const x = originX + c * cell;
    const y = originY + r * cell;
    ctx.fillStyle = r >= 3 && r <= 8 ? "#f4efe4" : "#ffffff";
    ctx.fillRect(x, y, cell, cell);
    const right = c === 8 || c % 3 === 2;
    const down = r === 11 || r % 3 === 2;
    if (c === 0 || r === 0) {
      ctx.strokeStyle = "#1d1914";
      ctx.lineWidth = 2.5;
      ctx.beginPath();
      if (c === 0) {
        ctx.moveTo(x, y);
        ctx.lineTo(x, y + cell);
      }
      if (r === 0) {
        ctx.moveTo(x, y);
        ctx.lineTo(x + cell, y);
      }
      ctx.stroke();
    }
    ctx.strokeStyle = right ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = right ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x + cell, y);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    ctx.strokeStyle = down ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = down ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x, y + cell);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    const given = puzzle[i];
    const digit = solution ? solution[i] : given;
    if (!digit) continue;
    ctx.fillStyle = solution && !given ? "#1d4ed8" : "#1d1914";
    ctx.font = `${solution && !given ? 500 : 700} ${Math.round(cell * 0.52)}px "Avenir Next", "Segoe UI", sans-serif`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText(String(digit), x + cell / 2, y + cell / 2 + 1);
  }
  return height;
}

export function rectPngBlob(puzzle, solution) {
  const cell = 42;
  const width = cell * 9;
  const height = cell * 12;
  const pad = 24;
  const gap = 28;
  const header = 36;
  const canvas = document.createElement("canvas");
  canvas.width = pad * 2 + width * 2 + gap;
  canvas.height = pad * 2 + header + height;
  const ctx = canvas.getContext("2d");
  ctx.fillStyle = "#fffdf8";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  drawCaption(ctx, "Gattai rectangle puzzle", pad, pad + 12, width);
  drawCaption(ctx, "Gattai rectangle solution", pad + width + gap, pad + 12, width);
  drawRectGrid(ctx, puzzle, null, pad, pad + header, width);
  drawRectGrid(ctx, puzzle, solution, pad + width + gap, pad + header, width);
  return new Promise((resolve, reject) => {
    canvas.toBlob((blob) => {
      if (blob) resolve(blob);
      else reject(new Error("Could not render the grid image"));
    }, "image/png");
  });
}

function drawClassic16Grid(ctx, puzzle, solution, originX, originY, size) {
  const cell = size / 16;
  for (let i = 0; i < 256; i++) {
    const row = (i / 16) | 0;
    const column = i % 16;
    const x = originX + column * cell;
    const y = originY + row * cell;
    ctx.fillStyle = "#ffffff";
    ctx.fillRect(x, y, cell, cell);
    const right = column === 15 || column % 4 === 3;
    const down = row === 15 || row % 4 === 3;
    ctx.strokeStyle = "#e4dccf";
    ctx.lineWidth = 1;
    ctx.strokeRect(x, y, cell, cell);
    ctx.strokeStyle = "#1d1914";
    ctx.lineWidth = 2.5;
    ctx.beginPath();
    if (column === 0) {
      ctx.moveTo(x, y);
      ctx.lineTo(x, y + cell);
    }
    if (row === 0) {
      ctx.moveTo(x, y);
      ctx.lineTo(x + cell, y);
    }
    if (right) {
      ctx.moveTo(x + cell, y);
      ctx.lineTo(x + cell, y + cell);
    }
    if (down) {
      ctx.moveTo(x, y + cell);
      ctx.lineTo(x + cell, y + cell);
    }
    ctx.stroke();
    const given = puzzle[i];
    const digit = solution ? solution[i] : given;
    if (!digit) continue;
    ctx.fillStyle = solution && !given ? "#1d4ed8" : "#1d1914";
    ctx.font = `${solution && !given ? 500 : 700} ${Math.round(cell * (digit > 9 ? 0.42 : 0.5))}px "Avenir Next", "Segoe UI", sans-serif`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText(String(digit), x + cell / 2, y + cell / 2 + 1);
  }
}

export function classic16PngBlob(puzzle, solution) {
  const size = 560;
  const pad = 24;
  const gap = 28;
  const header = 36;
  const canvas = document.createElement("canvas");
  canvas.width = pad * 2 + size * 2 + gap;
  canvas.height = pad * 2 + header + size;
  const ctx = canvas.getContext("2d");
  ctx.fillStyle = "#fffdf8";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  drawCaption(ctx, "Classic 16×16 puzzle", pad, pad + 12, size);
  drawCaption(ctx, "Classic 16×16 solution", pad + size + gap, pad + 12, size);
  drawClassic16Grid(ctx, puzzle, null, pad, pad + header, size);
  drawClassic16Grid(ctx, puzzle, solution, pad + size + gap, pad + header, size);
  return new Promise((resolve, reject) => {
    canvas.toBlob((blob) => {
      if (blob) resolve(blob);
      else reject(new Error("Could not render the grid image"));
    }, "image/png");
  });
}

function drawEitherOrGrid(ctx, puzzle, solution, originX, originY, size) {
  const cell = size / 9;
  ctx.fillStyle = "#ffffff";
  ctx.fillRect(originX, originY, size, size);
  ctx.strokeStyle = "#1d1914";
  ctx.lineWidth = 3;
  ctx.strokeRect(originX + 1.5, originY + 1.5, size - 3, size - 3);
  for (let i = 0; i < 81; i++) {
    const r = (i / 9) | 0;
    const c = i % 9;
    const x = originX + c * cell;
    const y = originY + r * cell;
    ctx.strokeStyle = c % 3 === 2 && c !== 8 ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = c % 3 === 2 && c !== 8 ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x + cell, y);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    ctx.strokeStyle = r % 3 === 2 && r !== 8 ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = r % 3 === 2 && r !== 8 ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x, y + cell);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    if (!solution) continue;
    ctx.fillStyle = "#1d4ed8";
    ctx.font = `500 ${Math.round(cell * 0.52)}px "Avenir Next", "Segoe UI", sans-serif`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText(String(solution[i]), x + cell / 2, y + cell / 2 + 1);
  }
  const badge = Math.max(12, cell * 0.34);
  ctx.font = `700 ${Math.round(badge * 0.72)}px "Avenir Next", "Segoe UI", sans-serif`;
  ctx.textAlign = "center";
  ctx.textBaseline = "middle";
  for (let i = 0; i < 144; i++) {
    if (!puzzle[i]) continue;
    const { cell: anchor, kind } = eitherOrAnchor(i);
    const r = (anchor / 9) | 0;
    const c = anchor % 9;
    const x = originX + c * cell + (kind === "h" ? cell : cell / 2);
    const y = originY + r * cell + (kind === "h" ? cell / 2 : cell);
    ctx.fillStyle = "#1d1914";
    ctx.beginPath();
    ctx.arc(x, y, badge / 2, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = "#fffdf8";
    ctx.fillText(String(puzzle[i]), x, y + 0.5);
  }
}

export function eitherOrPngBlob(puzzle, solution) {
  const size = 540;
  const pad = 28;
  const gap = 28;
  const header = 36;
  const canvas = document.createElement("canvas");
  canvas.width = pad * 2 + size * 2 + gap;
  canvas.height = pad * 2 + header + size;
  const ctx = canvas.getContext("2d");
  ctx.fillStyle = "#fffdf8";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  drawCaption(ctx, "Either Or puzzle", pad, pad + 12, size);
  drawCaption(ctx, "Either Or solution", pad + size + gap, pad + 12, size);
  drawEitherOrGrid(ctx, puzzle, null, pad, pad + header, size);
  drawEitherOrGrid(ctx, puzzle, solution, pad + size + gap, pad + header, size);
  return new Promise((resolve, reject) => {
    canvas.toBlob((blob) => {
      if (blob) resolve(blob);
      else reject(new Error("Could not render the grid image"));
    }, "image/png");
  });
}

function drawExtendedGrid(ctx, puzzle, solution, originX, originY, size) {
  const cell = size / 12;
  for (let i = 0; i < 144; i++) {
    const r = (i / 12) | 0;
    const c = i % 12;
    const x = originX + c * cell;
    const y = originY + r * cell;
    if (extendedBlack(i)) {
      ctx.fillStyle = "#1d1914";
      ctx.fillRect(x, y, cell, cell);
      continue;
    }
    ctx.fillStyle = "#ffffff";
    ctx.fillRect(x, y, cell, cell);
    const right = c === 11 || extendedBlack(i + 1) || c % 3 === 2;
    const down = r === 11 || extendedBlack(i + 12) || r % 3 === 2;
    const left = c === 0 || extendedBlack(i - 1);
    const up = r === 0 || extendedBlack(i - 12);
    ctx.strokeStyle = "#1d1914";
    ctx.lineWidth = 2.5;
    ctx.beginPath();
    if (left) {
      ctx.moveTo(x, y);
      ctx.lineTo(x, y + cell);
    }
    if (up) {
      ctx.moveTo(x, y);
      ctx.lineTo(x + cell, y);
    }
    ctx.stroke();
    ctx.strokeStyle = right ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = right ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x + cell, y);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    ctx.strokeStyle = down ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = down ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x, y + cell);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    const given = puzzle[i];
    const digit = solution ? solution[i] : given;
    if (!digit) continue;
    ctx.fillStyle = solution && !given ? "#1d4ed8" : "#1d1914";
    ctx.font = `${solution && !given ? 500 : 700} ${Math.round(cell * 0.52)}px "Avenir Next", "Segoe UI", sans-serif`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText(String(digit), x + cell / 2, y + cell / 2 + 1);
  }
}

export function extendedPngBlob(puzzle, solution) {
  const size = 480;
  const pad = 24;
  const gap = 28;
  const header = 36;
  const canvas = document.createElement("canvas");
  canvas.width = pad * 2 + size * 2 + gap;
  canvas.height = pad * 2 + header + size;
  const ctx = canvas.getContext("2d");
  ctx.fillStyle = "#fffdf8";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  drawCaption(ctx, "Extended puzzle", pad, pad + 12, size);
  drawCaption(ctx, "Extended solution", pad + size + gap, pad + 12, size);
  drawExtendedGrid(ctx, puzzle, null, pad, pad + header, size);
  drawExtendedGrid(ctx, puzzle, solution, pad + size + gap, pad + header, size);
  return new Promise((resolve, reject) => {
    canvas.toBlob((blob) => {
      if (blob) resolve(blob);
      else reject(new Error("Could not render the grid image"));
    }, "image/png");
  });
}

export function disjointGridsPngBlob(puzzle, solution) {
  const size = 360;
  const pad = 24;
  const gap = 28;
  const header = 32;
  const rowGap = 36;
  const canvas = document.createElement("canvas");
  canvas.width = pad * 2 + size * 2 + gap;
  canvas.height = pad * 2 + header * 2 + size * 2 + rowGap;
  const ctx = canvas.getContext("2d");
  ctx.fillStyle = "#fffdf8";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  const left = pad;
  const right = pad + size + gap;
  const top = pad + header;
  const bottom = pad + header + size + rowGap + header;
  drawCaption(ctx, "Puzzle Grid A", left, pad + 12, size);
  drawCaption(ctx, "Solution Grid A", right, pad + 12, size);
  drawCaption(ctx, "Puzzle Grid B", left, pad + header + size + rowGap + 12, size);
  drawCaption(ctx, "Solution Grid B", right, pad + header + size + rowGap + 12, size);
  const slice = (grid, offset) => grid.subarray(offset, offset + 81);
  drawGrid(ctx, slice(puzzle, 0), null, "", left, top, size);
  drawGrid(ctx, slice(puzzle, 0), slice(solution, 0), "", right, top, size);
  drawGrid(ctx, slice(puzzle, 81), null, "", left, bottom, size);
  drawGrid(ctx, slice(puzzle, 81), slice(solution, 81), "", right, bottom, size);
  return new Promise((resolve, reject) => {
    canvas.toBlob((blob) => {
      if (blob) resolve(blob);
      else reject(new Error("Could not render the grid image"));
    }, "image/png");
  });
}

function drawIntersectionGrid(ctx, puzzle, solution, originX, originY, size) {
  const cell = size / 9;
  ctx.fillStyle = "#ffffff";
  ctx.fillRect(originX, originY, size, size);
  ctx.strokeStyle = "#1d1914";
  ctx.lineWidth = 3;
  ctx.strokeRect(originX + 1.5, originY + 1.5, size - 3, size - 3);
  for (let i = 0; i < 81; i++) {
    const r = (i / 9) | 0;
    const c = i % 9;
    const x = originX + c * cell;
    const y = originY + r * cell;
    ctx.strokeStyle = c % 3 === 2 && c !== 8 ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = c % 3 === 2 && c !== 8 ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x + cell, y);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    ctx.strokeStyle = r % 3 === 2 && r !== 8 ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = r % 3 === 2 && r !== 8 ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x, y + cell);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    if (puzzle[i]) {
      ctx.fillStyle = "#1d1914";
      ctx.font = `700 ${Math.round(cell * 0.22)}px "Avenir Next", "Segoe UI", sans-serif`;
      ctx.textAlign = "left";
      ctx.textBaseline = "top";
      ctx.fillText(String(puzzle[i]), x + 3, y + 3);
    }
    if (solution) {
      ctx.fillStyle = "#1d4ed8";
      ctx.font = `500 ${Math.round(cell * 0.48)}px "Avenir Next", "Segoe UI", sans-serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText(String(solution[i]), x + cell / 2, y + cell / 2 + 2);
    }
  }
}

function drawPencilmarkGrid(ctx, puzzle, solution, originX, originY, size) {
  const cell = size / 9;
  ctx.fillStyle = "#ffffff";
  ctx.fillRect(originX, originY, size, size);
  ctx.strokeStyle = "#1d1914";
  ctx.lineWidth = 3;
  ctx.strokeRect(originX + 1.5, originY + 1.5, size - 3, size - 3);
  for (let i = 0; i < 81; i++) {
    const r = (i / 9) | 0;
    const c = i % 9;
    const x = originX + c * cell;
    const y = originY + r * cell;
    ctx.strokeStyle = c % 3 === 2 && c !== 8 ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = c % 3 === 2 && c !== 8 ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x + cell, y);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    ctx.strokeStyle = r % 3 === 2 && r !== 8 ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = r % 3 === 2 && r !== 8 ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x, y + cell);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    if (puzzle[i]) {
      ctx.fillStyle = "#1d1914";
      ctx.font = `700 ${Math.round(cell * 0.2)}px "Avenir Next", "Segoe UI", sans-serif`;
      ctx.textAlign = "left";
      ctx.textBaseline = "top";
      ctx.fillText(pencilmarkLabel(puzzle[i]), x + 3, y + 3);
    }
    if (solution) {
      ctx.fillStyle = "#1d4ed8";
      ctx.font = `500 ${Math.round(cell * 0.48)}px "Avenir Next", "Segoe UI", sans-serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText(String(solution[i]), x + cell / 2, y + cell / 2 + 2);
    }
  }
}

function edgesTitleFor(kind) {
  return kind === "sandwich" ? "Sandwich" : kind === "edge-difference" ? "Edge difference" : kind === "skyscraper" ? "Skyscraper" : kind === "x-sums" ? "X-sums" : "Sum before nine";
}

function drawEdgesBoard(ctx, puzzle, solution, variant, originX, originY, size) {
  const four = variant === "skyscraper" || variant === "x-sums" || variant === "sum-before-nine";
  const margin = Math.round(size * 0.08);
  const gridSize = size - margin * (four ? 2 : 1) - (four ? 0 : margin);
  const gridX = originX + margin;
  const gridY = originY + margin;
  const cell = gridSize / 9;
  ctx.fillStyle = "#1d1914";
  ctx.font = `700 ${Math.round(cell * 0.28)}px "Avenir Next", "Segoe UI", sans-serif`;
  ctx.textAlign = "center";
  ctx.textBaseline = "middle";
  for (let i = 0; i < 9; i++) {
    if (puzzle.clues[9 + i] >= 0) ctx.fillText(String(puzzle.clues[9 + i]), gridX + i * cell + cell / 2, originY + margin / 2);
    if (puzzle.clues[i] >= 0) ctx.fillText(String(puzzle.clues[i]), originX + margin / 2, gridY + i * cell + cell / 2);
    if (four && puzzle.clues[18 + i] >= 0) ctx.fillText(String(puzzle.clues[18 + i]), gridX + gridSize + margin / 2, gridY + i * cell + cell / 2);
    if (four && puzzle.clues[27 + i] >= 0) ctx.fillText(String(puzzle.clues[27 + i]), gridX + i * cell + cell / 2, gridY + gridSize + margin / 2);
  }
  ctx.fillStyle = "#ffffff";
  ctx.fillRect(gridX, gridY, gridSize, gridSize);
  ctx.strokeStyle = "#1d1914";
  ctx.lineWidth = 3;
  ctx.strokeRect(gridX + 1.5, gridY + 1.5, gridSize - 3, gridSize - 3);
  for (let i = 0; i < 81; i++) {
    const r = (i / 9) | 0;
    const c = i % 9;
    const x = gridX + c * cell;
    const y = gridY + r * cell;
    ctx.strokeStyle = c % 3 === 2 && c !== 8 ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = c % 3 === 2 && c !== 8 ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x + cell, y);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    ctx.strokeStyle = r % 3 === 2 && r !== 8 ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = r % 3 === 2 && r !== 8 ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x, y + cell);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    if (solution) {
      ctx.fillStyle = puzzle.grid[i] ? "#1d1914" : "#1d4ed8";
      ctx.font = `${puzzle.grid[i] ? 700 : 500} ${Math.round(cell * 0.48)}px "Avenir Next", "Segoe UI", sans-serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText(String(solution[i]), x + cell / 2, y + cell / 2 + 1);
    } else if (puzzle.grid[i]) {
      ctx.fillStyle = "#1d1914";
      ctx.font = `700 ${Math.round(cell * 0.48)}px "Avenir Next", "Segoe UI", sans-serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText(String(puzzle.grid[i]), x + cell / 2, y + cell / 2 + 1);
    }
  }
}

export function edgesPngBlob(puzzle, solution, variant) {
  const size = 540;
  const pad = 28;
  const gap = 28;
  const header = 36;
  const title = edgesTitleFor(variant);
  const canvas = document.createElement("canvas");
  canvas.width = pad * 2 + size * 2 + gap;
  canvas.height = pad * 2 + header + size;
  const ctx = canvas.getContext("2d");
  ctx.fillStyle = "#fffdf8";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  drawCaption(ctx, `${title} puzzle`, pad, pad + 12, size);
  drawCaption(ctx, `${title} solution`, pad + size + gap, pad + 12, size);
  drawEdgesBoard(ctx, puzzle, null, variant, pad, pad + header, size);
  drawEdgesBoard(ctx, puzzle, solution, variant, pad + size + gap, pad + header, size);
  return new Promise((resolve, reject) => {
    canvas.toBlob((blob) => {
      if (blob) resolve(blob);
      else reject(new Error("Could not render the grid image"));
    }, "image/png");
  });
}

export function pencilmarkPngBlob(puzzle, solution, title) {
  const size = 540;
  const pad = 28;
  const gap = 28;
  const header = 36;
  const canvas = document.createElement("canvas");
  canvas.width = pad * 2 + size * 2 + gap;
  canvas.height = pad * 2 + header + size;
  const ctx = canvas.getContext("2d");
  ctx.fillStyle = "#fffdf8";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  drawCaption(ctx, `${title} puzzle`, pad, pad + 12, size);
  drawCaption(ctx, `${title} solution`, pad + size + gap, pad + 12, size);
  drawPencilmarkGrid(ctx, puzzle, null, pad, pad + header, size);
  drawPencilmarkGrid(ctx, puzzle, solution, pad + size + gap, pad + header, size);
  return new Promise((resolve, reject) => {
    canvas.toBlob((blob) => {
      if (blob) resolve(blob);
      else reject(new Error("Could not render the grid image"));
    }, "image/png");
  });
}

export function intersectionPngBlob(puzzle, solution, title) {
  const size = 540;
  const pad = 28;
  const gap = 28;
  const header = 36;
  const canvas = document.createElement("canvas");
  canvas.width = pad * 2 + size * 2 + gap;
  canvas.height = pad * 2 + header + size;
  const ctx = canvas.getContext("2d");
  ctx.fillStyle = "#fffdf8";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  drawCaption(ctx, `${title} puzzle`, pad, pad + 12, size);
  drawCaption(ctx, `${title} solution`, pad + size + gap, pad + 12, size);
  drawIntersectionGrid(ctx, puzzle, null, pad, pad + header, size);
  drawIntersectionGrid(ctx, puzzle, solution, pad + size + gap, pad + header, size);
  return new Promise((resolve, reject) => {
    canvas.toBlob((blob) => {
      if (blob) resolve(blob);
      else reject(new Error("Could not render the grid image"));
    }, "image/png");
  });
}

export async function copyGridImage(puzzle, solution, marked, filename, kind) {
  const blobPromise =
    kind === "classic16"
      ? classic16PngBlob(puzzle, solution)
      : kind === "either-or"
        ? eitherOrPngBlob(puzzle, solution)
        : kind === "extended"
          ? extendedPngBlob(puzzle, solution)
          : kind === "disjoint-grids"
            ? disjointGridsPngBlob(puzzle, solution)
            : kind === "intersection_sum" || kind === "intersection_product" || kind === "intersection_pencilmark"
              ? intersectionPngBlob(puzzle, solution, kind === "intersection_sum" ? "Intersection Sums" : kind === "intersection_product" ? "Intersection Products" : "Intersection Pencilmarks")
            : kind === "pencilmark" || kind === "pencilmark-2" || kind === "pencilmark-3"
              ? pencilmarkPngBlob(puzzle, solution, kind === "pencilmark-3" ? "Pencilmark 3" : "Pencilmark 2")
            : kind === "sandwich" || kind === "edge-difference" || kind === "skyscraper" || kind === "x-sums" || kind === "sum-before-nine"
              ? edgesPngBlob(puzzle, solution, kind)
            : kind === "rectangle"
              ? rectPngBlob(puzzle, solution)
              : kind === "slide" || kind === true
                ? gattaiPngBlob(puzzle, solution, "Gattai slide")
                : gridPngBlob(puzzle, solution, marked);
  const canWriteImage =
    typeof ClipboardItem === "function" &&
    navigator.clipboard &&
    typeof navigator.clipboard.write === "function";
  if (canWriteImage) {
    try {
      // Pass a promise so the clipboard write stays inside the click gesture.
      await navigator.clipboard.write([new ClipboardItem({ "image/png": blobPromise })]);
      return { copied: true, downloaded: false };
    } catch {
      // Fall through to a download when the browser refuses image clipboard writes.
    }
  }
  downloadBlob(await blobPromise, filename);
  return { copied: false, downloaded: true };
}

export function flashButton(button, label) {
  const original = button.dataset.label || button.textContent;
  button.dataset.label = original;
  button.textContent = label;
  setTimeout(() => {
    button.textContent = button.dataset.label;
  }, 1400);
}
