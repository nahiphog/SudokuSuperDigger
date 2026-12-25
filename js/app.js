import { clueCount, puzzleToString, stringToPuzzle, verifyUnique } from "./solver.js";
import { verifyVariant } from "./variant.js";
import {
  copyGridImage,
  copyText,
  flashButton,
  renderPuzzleGrid,
  renderSolutionGrid,
} from "./board.js";

const panel = {
  start: document.getElementById("start-button"),
  stop: document.getElementById("stop-button"),
  progress: document.getElementById("progress"),
  progressText: document.getElementById("progress-text"),
  status: document.getElementById("status"),
  chain: document.getElementById("breakthrough-chain"),
  times: document.getElementById("breakthrough-times"),
  result: document.getElementById("result"),
  puzzleGrid: document.getElementById("puzzle-grid"),
  solutionGrid: document.getElementById("solution-grid"),
  clueCount: document.getElementById("clue-count"),
  puzzleString: document.getElementById("puzzle-string"),
  copyText: document.getElementById("copy-text-button"),
  copyImage: document.getElementById("copy-image-button"),
  verify: document.getElementById("verify"),
  rules: document.getElementById("rules"),
  title: document.getElementById("search-title"),
  workers: [],
  puzzle: null,
  solution: null,
};

const chooser = document.getElementById("variant-chooser");
const lede = document.getElementById("lede");
const eyebrow = document.getElementById("eyebrow");

let variant = "classic";
let searching = false;
let settled = true;
let best = 81;
let steps = [];
let started = 0;
let tick = 0;
let lastSameAt = 0;

const copy = {
  classic: {
    eyebrow: "Classic 9×9",
    title: "Classic search",
    lede:
      "Search for a classic Sudoku with as few givens as possible. The search keeps going until you press Stop, and every better puzzle is checked for a unique solution before it is shown.",
    rules: "Normal Sudoku rules: each row, column, and 3×3 box contains the digits 1 to 9 once.",
  },
  diagonal: {
    eyebrow: "Diagonal 9×9",
    title: "Diagonal search",
    lede:
      "Search for a diagonal Sudoku with as few givens as possible. Digits may not repeat on either main diagonal. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules, plus no repeated digit on (R1C1, R2C2, …, R9C9) or (R1C9, R2C8, …, R9C1).",
  },
  anti: {
    eyebrow: "Anti-diagonal 9×9",
    title: "Anti-diagonal search",
    lede:
      "Search for an anti-diagonal Sudoku with as few givens as possible. Each marked diagonal uses exactly three digits, and each of its three triplets is a permutation of those same three digits. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules. Each marked diagonal uses exactly three digits, and each triplet — (R1C1, R2C2, R3C3), (R4C4, R5C5, R6C6), (R7C7, R8C8, R9C9), and the matching anti-diagonal triplets — is a permutation of those three digits.",
  },
  queen: {
    eyebrow: "Queen 9×9",
    title: "Queen search",
    lede:
      "Search for a Queen Sudoku with as few givens as possible. No two 9s share a diagonal. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules apply. Also, 9s cannot see each other along any diagonal: no two cells containing 9 satisfy |row difference| = |column difference|.",
  },
  dutch: {
    eyebrow: "Dutch flatmates 9×9",
    title: "Dutch flatmates search",
    lede:
      "Search for a Dutch flatmates Sudoku with as few givens as possible. Every 5 has a 1 directly above it, a 9 directly below it, or both. The search keeps going until you press Stop.",
    rules:
      "Normal sudoku rules apply. Every 5 in the grid has a 1 directly above it, a 9 directly below it, or both. A 5 in the top row must have a 9 directly below it, and a 5 in the bottom row must have a 1 directly above it.",
  },
  pole: {
    eyebrow: "Pole Position 9×9",
    title: "Pole Position search",
    lede:
      "Search for a Pole Position Sudoku with as few givens as possible. The first number in each row or column shows where the 1 sits in that row or column. The search keeps going until you press Stop.",
    rules:
      "Normal sudoku rules apply. Also, the first number in each row or column (i.e., the leftmost or topmost cell) indicates the position of the number 1 within that row or column.",
  },
  sums: {
    eyebrow: "Symmetric Sums 9×9",
    title: "Symmetric Sums search",
    lede:
      "Search for a Symmetric Sums Sudoku with as few givens as possible. Cells in symmetrical positions about the centre sum to 10. The search keeps going until you press Stop.",
    rules:
      "Normal sudoku rules apply. The contents of any two cells in symmetrical positions about the centre of the grid sum to 10. For example, if R1C2 = 4, then R9C8 = 10 - 4 = 6.",
  },
};

function workerCount() {
  const n = navigator.hardwareConcurrency || 2;
  return Math.max(1, Math.min(8, n));
}

function randomSeedString() {
  const buf = new Uint32Array(2);
  crypto.getRandomValues(buf);
  return ((BigInt(buf[0]) << 32n) | BigInt(buf[1])).toString();
}

function formatElapsed(ms) {
  const seconds = ms / 1000;
  if (seconds < 10) return `${seconds.toFixed(2)} s`;
  return `${seconds.toFixed(1)} s`;
}

function markDiagonals() {
  return variant === "diagonal" || variant === "anti";
}

function verifyPuzzle(puzzle) {
  if (variant === "classic") {
    const result = verifyUnique(puzzle);
    result.ok = Boolean(result.complete && result.unique && result.solution);
    return result;
  }
  return verifyVariant(variant, puzzle);
}

function renderBreakthroughs() {
  if (!steps.length) {
    panel.chain.textContent = "";
    panel.times.replaceChildren();
    return;
  }
  panel.chain.textContent = steps.map((step) => String(step.clues)).join("→");
  panel.times.replaceChildren();
  for (const step of steps) {
    const item = document.createElement("li");
    item.textContent = `${step.clues} clues at ${formatElapsed(step.elapsedMs)}`;
    panel.times.appendChild(item);
  }
}

function showBoard(puzzleStr, check) {
  const puzzle = stringToPuzzle(puzzleStr);
  panel.puzzle = puzzle;
  panel.solution = check.solution;
  renderPuzzleGrid(panel.puzzleGrid, puzzle, markDiagonals());
  renderSolutionGrid(panel.solutionGrid, puzzle, check.solution, markDiagonals());
  panel.clueCount.textContent = `${check.clues} clues`;
  panel.puzzleString.textContent = puzzleStr;
  panel.verify.textContent =
    `Verified on this page: ${check.clues} givens, ${check.solutions} solution.`;
  panel.result.hidden = false;
  renderBreakthroughs();
}

function setSearching(on) {
  searching = on;
  panel.start.disabled = on;
  panel.stop.disabled = !on;
  panel.progress.hidden = !on;
  for (const button of chooser.querySelectorAll("button")) button.disabled = on;
  if (on) panel.status.textContent = "";
}

function stopWorkers() {
  for (const worker of panel.workers) {
    worker.postMessage({ type: "cancel" });
    worker.terminate();
  }
  panel.workers = [];
}

function finishSearch(message) {
  if (tick) {
    clearInterval(tick);
    tick = 0;
  }
  stopWorkers();
  setSearching(false);
  settled = true;
  if (message) panel.status.textContent = message;
}

function updateProgress() {
  const elapsed = formatElapsed(Date.now() - started);
  const bestText = best < 81 ? `${best} clues` : "starting";
  panel.progressText.textContent = `Searching… ${elapsed} · best so far ${bestText}`;
}

function acceptPuzzle(msg) {
  if (settled) return;
  let puzzle;
  try {
    puzzle = stringToPuzzle(msg.puzzle);
  } catch {
    return;
  }
  const check = verifyPuzzle(puzzle);
  const clues = clueCount(puzzle);
  if (!check.ok || clues !== msg.clues || !check.solution) return;
  if (
    typeof msg.solution === "string" &&
    msg.solution.length === 81 &&
    puzzleToString(check.solution) !== msg.solution
  ) {
    return;
  }
  if (clues > best) return;
  if (clues === best) {
    if (panel.puzzleString.textContent === msg.puzzle) return;
    if (Date.now() - lastSameAt < 2000) return;
    lastSameAt = Date.now();
    showBoard(msg.puzzle, check);
    panel.status.textContent = `Still searching. Another puzzle with ${clues} clues.`;
    return;
  }
  best = clues;
  lastSameAt = Date.now();
  steps.push({ clues, elapsedMs: Date.now() - started });
  showBoard(msg.puzzle, check);
  panel.status.textContent = "";
  updateProgress();
}

function startSearch() {
  if (searching) return;
  settled = false;
  best = 81;
  steps = [];
  lastSameAt = 0;
  started = Date.now();
  panel.result.hidden = true;
  panel.puzzle = null;
  panel.solution = null;
  panel.chain.textContent = "";
  panel.times.replaceChildren();
  setSearching(true);
  panel.progressText.textContent = "Searching… starting workers";
  tick = setInterval(updateProgress, 200);

  const fail = (message) => {
    if (settled) return;
    finishSearch(message);
  };

  try {
    const n = workerCount();
    const seed = randomSeedString();
    for (let i = 0; i < n; i++) {
      const worker = new Worker(new URL("./search-worker.js", import.meta.url), { type: "module" });
      panel.workers.push(worker);
      worker.onmessage = (event) => {
        const msg = event.data || {};
        if (settled) return;
        if (msg.type === "puzzle") {
          acceptPuzzle(msg);
          return;
        }
        if (msg.type === "error") fail(msg.message || "Search failed.");
      };
      worker.onerror = () => fail("A search worker failed to start.");
      worker.postMessage({ type: "start", variant, seed, stream: i + 1 });
    }
  } catch (err) {
    fail(err && err.message ? err.message : "Could not start the search.");
  }
}

function showVariant(next) {
  if (searching) return;
  variant = next;
  eyebrow.textContent = copy[variant].eyebrow;
  lede.textContent = copy[variant].lede;
  panel.title.textContent = copy[variant].title;
  panel.rules.textContent = copy[variant].rules;
  panel.result.hidden = true;
  panel.puzzle = null;
  panel.solution = null;
  panel.chain.textContent = "";
  panel.times.replaceChildren();
  panel.status.textContent = "";
  for (const button of chooser.querySelectorAll("button")) {
    const on = button.dataset.variant === variant;
    button.setAttribute("aria-pressed", on ? "true" : "false");
    button.classList.toggle("is-active", on);
  }
}

panel.start.addEventListener("click", startSearch);
panel.stop.addEventListener("click", () => {
  if (!searching || settled) return;
  const kept = best < 81 ? ` Best so far: ${best} clues.` : "";
  finishSearch(`Search stopped.${kept}`);
});

panel.copyText.addEventListener("click", async () => {
  const text = panel.puzzleString.textContent;
  if (!text) return;
  try {
    await copyText(text);
    flashButton(panel.copyText, "Copied");
  } catch {
    panel.status.textContent = "Copy failed. Select the string to copy it.";
  }
});

panel.copyImage.addEventListener("click", async () => {
  if (!panel.puzzle) return;
  try {
    const result = await copyGridImage(panel.puzzle, null, markDiagonals(), `${variant}-puzzle.png`);
    if (result.copied) flashButton(panel.copyImage, "Copied");
    else {
      panel.status.textContent =
        "This browser cannot put images on the clipboard, so the puzzle image was downloaded.";
    }
  } catch {
    panel.status.textContent = "Could not copy the puzzle image.";
  }
});

chooser.addEventListener("click", (event) => {
  const button = event.target.closest("button[data-variant]");
  if (!button) return;
  showVariant(button.dataset.variant);
});

panel.stop.disabled = true;
showVariant("classic");
