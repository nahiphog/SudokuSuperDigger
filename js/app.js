import { clueCount, puzzleToString, stringToPuzzle, verifyUnique } from "./solver.js";
import { verifyVariant } from "./variant.js";
import { formatRating, ratingMode, shouldDisplay } from "./rating.js";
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
  difficulty: document.getElementById("difficulty"),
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
let bestScore = Infinity;
let steps = [];
let started = 0;
let tick = 0;
let searchGen = 0;
let ratingSeq = 0;
let ratingQueue = [];
let ratingInFlight = 0;
let pendingStop = "";
const ratingWorkers = [];
const seenPuzzles = new Set();
const EQUAL_CLUE_QUEUE_CAP = 48;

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
  touchy: {
    eyebrow: "Touchy 9×9",
    title: "Touchy search",
    lede:
      "Search for a Touchy Sudoku with as few givens as possible. Each cell must touch a consecutive digit. The search keeps going until you press Stop.",
    rules:
      "Normal sudoku rules apply. Each cell must contain a digit that is orthogonally adjacent to at least one consecutive digit.",
  },
  quadro: {
    eyebrow: "Quadro 9×9",
    title: "Quadro search",
    lede:
      "Search for a Quadro Sudoku with as few givens as possible. No 2×2 box may be all odd or all even. The search keeps going until you press Stop.",
    rules: "Normal sudoku rules apply. No 2x2 box may be all odd or all even.",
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
  panel.chain.textContent = steps
    .filter((step) => step.kind === "clues")
    .map((step) => String(step.clues))
    .join("→");
  panel.times.replaceChildren();
  for (const step of steps) {
    const item = document.createElement("li");
    const rating = formatRating(step.rating, step.score);
    if (step.kind === "score") {
      item.textContent = `${step.clues} clues, easier ${rating}, at ${formatElapsed(step.elapsedMs)}`;
    } else {
      item.textContent = `${step.clues} clues, ${rating}, at ${formatElapsed(step.elapsedMs)}`;
    }
    panel.times.appendChild(item);
  }
}

function showBoard(puzzleStr, check, rating) {
  const puzzle = stringToPuzzle(puzzleStr);
  panel.puzzle = puzzle;
  panel.solution = check.solution;
  renderPuzzleGrid(panel.puzzleGrid, puzzle, markDiagonals());
  renderSolutionGrid(panel.solutionGrid, puzzle, check.solution, markDiagonals());
  panel.clueCount.textContent = `${check.clues} clues`;
  panel.difficulty.textContent = formatRating(rating.rating, rating.score);
  panel.puzzleString.textContent = puzzleStr;
  panel.verify.textContent =
    `Verified on this page: ${check.clues} givens, ${check.solutions} solution, ${formatRating(rating.rating, rating.score)}.`;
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

function ratingPoolSize() {
  const n = navigator.hardwareConcurrency || 2;
  return Math.max(1, Math.min(4, n));
}

function releaseRatingJob(worker, jobId) {
  if (worker.jobId === jobId) worker.jobId = 0;
  if (jobId) {
    ratingQueue = ratingQueue.filter((item) => item.id !== jobId);
    ratingInFlight = Math.max(0, ratingInFlight - 1);
  }
}

function onRatingMessage(worker, msg) {
  const jobId = worker.jobId;
  if (msg.id && jobId && msg.id !== jobId) return;
  const job = ratingQueue.find((item) => item.id === jobId) || null;
  releaseRatingJob(worker, jobId);
  if (job && job.gen === searchGen && msg.type === "rated" && Number.isFinite(msg.score) && msg.rating) {
    considerRated({
      ...job,
      rating: msg.rating,
      score: msg.score,
    });
  }
  pumpRating();
  maybeFinishStop();
}

function ensureRatingWorkers() {
  if (ratingWorkers.length) return;
  const n = ratingPoolSize();
  for (let i = 0; i < n; i++) {
    const worker = new Worker(new URL("./rating-worker.js", import.meta.url));
    worker.jobId = 0;
    worker.onmessage = (event) => onRatingMessage(worker, event.data || {});
    worker.onerror = () => {
      releaseRatingJob(worker, worker.jobId);
      pumpRating();
      maybeFinishStop();
    };
    ratingWorkers.push(worker);
  }
}

function trimEqualClueQueue() {
  if (best >= 81) return;
  const pending = ratingQueue.filter((job) => !job.inFlight && job.clues === best);
  const extra = pending.length - EQUAL_CLUE_QUEUE_CAP;
  if (extra <= 0) return;
  const drop = new Set(pending.slice(0, extra).map((job) => job.id));
  ratingQueue = ratingQueue.filter((job) => !drop.has(job.id));
}

function nextRatingJob() {
  let chosen = null;
  for (const job of ratingQueue) {
    if (job.inFlight || job.gen !== searchGen) continue;
    if (best < 81 && job.clues > best) continue;
    if (!chosen || job.clues < chosen.clues || (job.clues === chosen.clues && job.id < chosen.id)) {
      chosen = job;
    }
  }
  return chosen;
}

function pumpRating() {
  ensureRatingWorkers();
  ratingInFlight = ratingWorkers.filter((worker) => worker.jobId).length;
  ratingQueue = ratingQueue.filter((job) => job.gen === searchGen && (job.inFlight || best >= 81 || job.clues <= best));
  while (ratingInFlight < ratingWorkers.length) {
    const next = nextRatingJob();
    if (!next) return;
    const worker = ratingWorkers.find((item) => !item.jobId);
    if (!worker) return;
    next.inFlight = true;
    worker.jobId = next.id;
    ratingInFlight += 1;
    worker.postMessage({
      type: "rate",
      id: next.id,
      mode: ratingMode(next.variant),
      puzzle: next.puzzle,
      solution: next.solution,
    });
  }
}

function considerRated(job) {
  if (job.gen !== searchGen) return;
  let puzzle;
  try {
    puzzle = stringToPuzzle(job.puzzle);
  } catch {
    return;
  }
  const current = best < 81 ? { clues: best, score: bestScore } : null;
  const wouldShow = shouldDisplay({ clues: job.clues, score: job.score }, current);
  if (!wouldShow) {
    console.info(
      "rating-candidate",
      JSON.stringify({
        clues: job.clues,
        score: job.score,
        rating: job.rating,
        puzzle: job.puzzle,
        accepted: false,
        currentClues: current ? current.clues : null,
        currentScore: current ? current.score : null,
      })
    );
    return;
  }
  const check = verifyPuzzle(puzzle);
  const clues = clueCount(puzzle);
  const accepted = Boolean(check.ok && check.solution && clues === job.clues);
  console.info(
    "rating-candidate",
    JSON.stringify({
      clues: job.clues,
      score: job.score,
      rating: job.rating,
      puzzle: job.puzzle,
      accepted,
      currentClues: current ? current.clues : null,
      currentScore: current ? current.score : null,
    })
  );
  if (!accepted) return;
  if (
    typeof job.solution === "string" &&
    job.solution.length === 81 &&
    puzzleToString(check.solution) !== job.solution
  ) {
    return;
  }
  const fewer = !current || clues < current.clues;
  best = clues;
  bestScore = job.score;
  steps.push({
    kind: fewer ? "clues" : "score",
    clues,
    score: job.score,
    rating: job.rating,
    elapsedMs: job.elapsedMs,
    puzzle: job.puzzle,
  });
  showBoard(job.puzzle, check, job);
  if (!fewer) {
    panel.status.textContent = `Still searching. An easier puzzle with ${clues} clues.`;
  } else {
    panel.status.textContent = "";
  }
  updateProgress();
}

function finishSearch(message) {
  if (tick) {
    clearInterval(tick);
    tick = 0;
  }
  stopWorkers();
  setSearching(false);
  settled = true;
  searchGen += 1;
  ratingQueue = [];
  pendingStop = "";
  if (message) panel.status.textContent = message;
}

function maybeFinishStop() {
  if (!pendingStop) return;
  if (ratingInFlight || ratingQueue.some((job) => job.gen === searchGen)) return;
  const kept =
    best < 81
      ? ` Best so far: ${best} clues, ${formatRating(steps[steps.length - 1].rating, bestScore)}.`
      : "";
  finishSearch(`Search stopped.${kept}`);
}

function updateProgress() {
  const elapsed = formatElapsed(Date.now() - started);
  const bestText =
    best < 81 ? `${best} clues, ${formatRating(steps[steps.length - 1].rating, bestScore)}` : "starting";
  panel.progressText.textContent = `Searching… ${elapsed} · best so far ${bestText}`;
}

function acceptPuzzle(msg) {
  if (settled || pendingStop) return;
  if (typeof msg.puzzle !== "string" || msg.puzzle.length !== 81) return;
  let puzzle;
  try {
    puzzle = stringToPuzzle(msg.puzzle);
  } catch {
    return;
  }
  const clues = clueCount(puzzle);
  if (clues !== msg.clues || clues > best) return;
  if (typeof msg.solution !== "string" || msg.solution.length !== 81) return;
  if (seenPuzzles.has(msg.puzzle)) return;
  seenPuzzles.add(msg.puzzle);
  const id = ++ratingSeq;
  ratingQueue.push({
    id,
    gen: searchGen,
    variant,
    clues,
    puzzle: msg.puzzle,
    solution: msg.solution,
    elapsedMs: Date.now() - started,
    inFlight: false,
  });
  trimEqualClueQueue();
  pumpRating();
}

function startSearch() {
  if (searching) return;
  searchGen += 1;
  settled = false;
  pendingStop = "";
  best = 81;
  bestScore = Infinity;
  steps = [];
  seenPuzzles.clear();
  ratingQueue = [];
  started = Date.now();
  panel.result.hidden = true;
  panel.puzzle = null;
  panel.solution = null;
  panel.chain.textContent = "";
  panel.times.replaceChildren();
  panel.difficulty.textContent = "";
  setSearching(true);
  panel.progressText.textContent = "Searching… starting workers";
  tick = setInterval(updateProgress, 200);
  ensureRatingWorkers();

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
        if (settled || pendingStop) return;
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
  if (searching || pendingStop) return;
  searchGen += 1;
  ratingQueue = [];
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
  panel.difficulty.textContent = "";
  for (const button of chooser.querySelectorAll("button")) {
    const on = button.dataset.variant === variant;
    button.setAttribute("aria-pressed", on ? "true" : "false");
    button.classList.toggle("is-active", on);
  }
}

panel.start.addEventListener("click", startSearch);
panel.stop.addEventListener("click", () => {
  if (!searching || settled || pendingStop) return;
  stopWorkers();
  pendingStop = "Search stopped.";
  panel.status.textContent = "Search stopped. Finishing difficulty ratings…";
  maybeFinishStop();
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
