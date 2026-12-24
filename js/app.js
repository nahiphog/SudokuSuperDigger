import {
  clueCount,
  puzzleToString,
  stringToPuzzle,
  verifySeventeen,
} from "./solver.js";
import {
  copyGridImage,
  copyText,
  flashButton,
  renderPuzzleGrid,
  renderSolutionGrid,
} from "./board.js";

const STORAGE_KEY = "seventeen.generators.v1";
const generatorsEl = document.getElementById("generators");
const template = document.getElementById("generator-template");
const addButton = document.getElementById("add-button");

const cards = [];
let busyCard = null;

function loadCount() {
  const raw = localStorage.getItem(STORAGE_KEY);
  const n = Number(raw);
  if (!Number.isFinite(n) || n < 1) return 1;
  return Math.min(8, Math.floor(n));
}

function saveCount() {
  localStorage.setItem(STORAGE_KEY, String(cards.length));
}

function workerCount() {
  const n = navigator.hardwareConcurrency || 2;
  return Math.max(1, Math.min(8, n));
}

function randomSeedString() {
  const buf = new Uint32Array(2);
  crypto.getRandomValues(buf);
  return ((BigInt(buf[0]) << 32n) | BigInt(buf[1])).toString();
}

function setBusy(card, busy) {
  card.generate.disabled = busy;
  card.cancel.hidden = !busy;
  card.progress.hidden = !busy;
  if (busy) card.status.textContent = "";
}

function updateProgress(card, stats, started) {
  const elapsed = ((Date.now() - started) / 1000).toFixed(1);
  const best = stats.best < 81 ? `${stats.best} clues` : "starting";
  card.progressText.textContent =
    `Searching… ${elapsed}s · best so far ${best}` +
    ` · ${stats.checked18} eighteen-clue puzzles checked`;
}

function showResult(card, puzzleStr, solutionStr, elapsedMs, check) {
  const puzzle = stringToPuzzle(puzzleStr);
  const solution = stringToPuzzle(solutionStr);
  card.puzzle = puzzle;
  card.solution = solution;
  renderPuzzleGrid(card.puzzleGrid, puzzle, false);
  renderSolutionGrid(card.solutionGrid, puzzle, solution, false);
  card.puzzleString.textContent = puzzleStr;
  card.verify.textContent =
    `Verified on this page: ${check.clues} givens, ${check.solutions} solution.`;
  card.timing.textContent = `Found in ${(elapsedMs / 1000).toFixed(1)} seconds.`;
  card.result.hidden = false;
  card.status.textContent = "";
}

function stopWorkers(card) {
  for (const worker of card.workers) {
    worker.postMessage({ type: "cancel" });
    worker.terminate();
  }
  card.workers = [];
}

function finishSearch(card) {
  stopWorkers(card);
  setBusy(card, false);
  if (busyCard === card) busyCard = null;
  for (const other of cards) other.generate.disabled = false;
}

async function generate(card) {
  if (busyCard) return;
  busyCard = card;
  for (const other of cards) other.generate.disabled = true;
  setBusy(card, true);
  card.result.hidden = true;
  card.progressText.textContent = "Searching… starting workers";

  const started = Date.now();
  const n = workerCount();
  const seed = randomSeedString();
  const bestStats = { best: 81, checked18: 0, perWorker: [] };
  let settled = false;

  const tick = setInterval(() => {
    if (!settled) updateProgress(card, bestStats, started);
  }, 250);

  const fail = (message) => {
    if (settled) return;
    settled = true;
    clearInterval(tick);
    finishSearch(card);
    card.status.textContent = message;
  };

  try {
    for (let i = 0; i < n; i++) {
      const worker = new Worker(new URL("./worker.js", import.meta.url), { type: "module" });
      card.workers.push(worker);
      worker.onmessage = (event) => {
        const msg = event.data || {};
        if (settled) return;
        if (msg.type === "progress") {
          if (msg.best < bestStats.best) bestStats.best = msg.best;
          const prev = bestStats.perWorker[i] || 0;
          if (msg.checked18 > prev) {
            bestStats.checked18 += msg.checked18 - prev;
            bestStats.perWorker[i] = msg.checked18;
          }
          updateProgress(card, bestStats, started);
          return;
        }
        if (msg.type === "found") {
          // Independent check on the page. A worker result is not shown
          // unless this recount finds 17 clues and exactly one solution.
          let puzzle;
          try {
            puzzle = stringToPuzzle(msg.puzzle);
          } catch {
            fail("The generator returned an unreadable puzzle.");
            return;
          }
          const check = verifySeventeen(puzzle);
          const solutionOk =
            typeof msg.solution === "string" &&
            msg.solution.length === 81 &&
            check.solution &&
            puzzleToString(check.solution) === msg.solution;
          if (!check.ok || clueCount(puzzle) !== 17 || !solutionOk) {
            fail("The page rejected a puzzle that was not a verified 17-clue unique Sudoku.");
            return;
          }
          settled = true;
          clearInterval(tick);
          const elapsedMs = Date.now() - started;
          finishSearch(card);
          showResult(card, msg.puzzle, msg.solution, elapsedMs, check);
          return;
        }
        if (msg.type === "error") {
          fail(msg.message || "Search failed.");
        }
      };
      worker.onerror = () => fail("A search worker failed to start.");
      worker.postMessage({ type: "start", seed, stream: i + 1 });
    }
  } catch (err) {
    fail(err && err.message ? err.message : "Could not start the search.");
  }

  card.cancel.onclick = () => {
    if (settled) return;
    settled = true;
    clearInterval(tick);
    finishSearch(card);
    card.status.textContent = "Search cancelled.";
  };
}

function renumber() {
  cards.forEach((card, index) => {
    card.title.textContent = cards.length === 1 ? "Generator" : `Generator ${index + 1}`;
    card.remove.hidden = cards.length === 1;
  });
}

function addGenerator() {
  const node = template.content.firstElementChild.cloneNode(true);
  generatorsEl.appendChild(node);
  const card = {
    root: node,
    title: node.querySelector(".card-title"),
    remove: node.querySelector(".remove-button"),
    generate: node.querySelector(".generate-button"),
    cancel: node.querySelector(".cancel-button"),
    progress: node.querySelector(".progress"),
    progressText: node.querySelector(".progress-text"),
    status: node.querySelector(".status"),
    result: node.querySelector(".result"),
    puzzleGrid: node.querySelector(".puzzle-grid"),
    solutionGrid: node.querySelector(".solution-grid"),
    puzzleString: node.querySelector(".puzzle-string"),
    copyText: node.querySelector(".copy-text-button"),
    copyImage: node.querySelector(".copy-image-button"),
    verify: node.querySelector(".verify"),
    timing: node.querySelector(".timing"),
    workers: [],
    puzzle: null,
    solution: null,
  };
  card.generate.addEventListener("click", () => generate(card));
  card.remove.addEventListener("click", () => {
    if (busyCard === card) return;
    if (cards.length === 1) return;
    const index = cards.indexOf(card);
    cards.splice(index, 1);
    card.root.remove();
    saveCount();
    renumber();
  });
  card.copyText.addEventListener("click", async () => {
    const text = card.puzzleString.textContent;
    if (!text) return;
    try {
      await copyText(text);
      flashButton(card.copyText, "Copied");
      card.status.textContent = "";
    } catch {
      card.status.textContent = "Copy failed. Select the string to copy it.";
    }
  });
  card.copyImage.addEventListener("click", async () => {
    if (!card.puzzle) return;
    try {
      const result = await copyGridImage(card.puzzle, null, false, "seventeen-puzzle.png");
      if (result.copied) {
        flashButton(card.copyImage, "Copied");
        card.status.textContent = "";
      } else {
        card.status.textContent =
          "This browser cannot put images on the clipboard, so the puzzle image was downloaded.";
      }
    } catch {
      card.status.textContent = "Could not copy the puzzle image.";
    }
  });
  cards.push(card);
  renumber();
  saveCount();
}

addButton.addEventListener("click", () => {
  if (cards.length >= 8) return;
  addGenerator();
});

const initial = loadCount();
for (let i = 0; i < initial; i++) addGenerator();
