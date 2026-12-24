import {
  clueCount,
  puzzleToString,
  stringToPuzzle,
  verifyVariant,
} from "./variant.js";
import {
  copyGridImage,
  copyText,
  flashButton,
  renderPuzzleGrid,
  renderSolutionGrid,
} from "./board.js";

const panels = {
  diagonal: bindPanel("diagonal"),
  anti: bindPanel("anti"),
};

let activeSearch = null;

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

function bindPanel(variant) {
  const root = document.getElementById(`${variant}-panel`);
  return {
    variant,
    root,
    start: root.querySelector(".variant-start"),
    stop: root.querySelector(".variant-stop"),
    limit: root.querySelector(".variant-limit"),
    progress: root.querySelector(".progress"),
    progressText: root.querySelector(".progress-text"),
    status: root.querySelector(".status"),
    chain: root.querySelector(".breakthrough-chain"),
    times: root.querySelector(".breakthrough-times"),
    result: root.querySelector(".result"),
    puzzleGrid: root.querySelector(".puzzle-grid"),
    solutionGrid: root.querySelector(".solution-grid"),
    clueCount: root.querySelector(".clue-count"),
    puzzleString: root.querySelector(".puzzle-string"),
    copyText: root.querySelector(".copy-text-button"),
    copyImage: root.querySelector(".copy-image-button"),
    verify: root.querySelector(".verify"),
    workers: [],
    puzzle: null,
    solution: null,
  };
}

function renderBreakthroughs(panel, steps) {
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

function showBest(panel, puzzleStr, check, steps) {
  const puzzle = stringToPuzzle(puzzleStr);
  panel.puzzle = puzzle;
  panel.solution = check.solution;
  renderPuzzleGrid(panel.puzzleGrid, puzzle, true);
  renderSolutionGrid(panel.solutionGrid, puzzle, check.solution, true);
  panel.clueCount.textContent = `${check.clues} clues`;
  panel.puzzleString.textContent = puzzleStr;
  panel.verify.textContent =
    `Verified on this page: ${check.clues} givens, ${check.solutions} solution.`;
  panel.result.hidden = false;
  renderBreakthroughs(panel, steps);
}

function setSearching(panel, searching) {
  panel.start.disabled = searching;
  panel.stop.hidden = !searching;
  panel.limit.disabled = searching;
  panel.progress.hidden = !searching;
  if (searching) panel.status.textContent = "";
}

function stopWorkers(panel) {
  for (const worker of panel.workers) {
    worker.postMessage({ type: "cancel" });
    worker.terminate();
  }
  panel.workers = [];
}

function finishSearch(panel, message) {
  if (panel.tick) {
    clearInterval(panel.tick);
    panel.tick = 0;
  }
  if (panel.limitTimer) {
    clearTimeout(panel.limitTimer);
    panel.limitTimer = 0;
  }
  stopWorkers(panel);
  setSearching(panel, false);
  if (activeSearch === panel) activeSearch = null;
  if (message) panel.status.textContent = message;
}

function readLimitMs(panel) {
  const raw = panel.limit.value.trim();
  if (!raw) return 0;
  const seconds = Number(raw);
  if (!Number.isFinite(seconds) || seconds <= 0) return -1;
  return Math.round(seconds * 1000);
}

function startSearch(panel) {
  if (activeSearch) {
    panel.status.textContent = "Stop the running search before starting another.";
    return;
  }
  const limitMs = readLimitMs(panel);
  if (limitMs < 0) {
    panel.status.textContent = "Enter a time limit in seconds, or leave it blank.";
    return;
  }

  activeSearch = panel;
  const steps = [];
  let best = 81;
  let settled = false;
  const started = Date.now();

  panel.result.hidden = true;
  panel.puzzle = null;
  panel.chain.textContent = "";
  panel.times.replaceChildren();
  setSearching(panel, true);
  panel.progressText.textContent = "Searching… starting workers";

  const updateProgress = () => {
    const elapsed = formatElapsed(Date.now() - started);
    const bestText = best < 81 ? `${best} clues` : "starting";
    panel.progressText.textContent = `Searching… ${elapsed} · best so far ${bestText}`;
  };
  panel.tick = setInterval(updateProgress, 200);

  const fail = (message) => {
    if (settled) return;
    settled = true;
    finishSearch(panel, message);
  };

  const acceptBreakthrough = (msg) => {
    if (settled) return;
    let puzzle;
    try {
      puzzle = stringToPuzzle(msg.puzzle);
    } catch {
      return;
    }
    const check = verifyVariant(panel.variant, puzzle);
    const clues = clueCount(puzzle);
    if (!check.ok || clues !== msg.clues || clues >= best) return;
    if (
      typeof msg.solution === "string" &&
      msg.solution.length === 81 &&
      check.solution &&
      puzzleToString(check.solution) !== msg.solution
    ) {
      return;
    }
    best = clues;
    const elapsedMs = Date.now() - started;
    steps.push({ clues, elapsedMs });
    showBest(panel, msg.puzzle, check, steps);
    updateProgress();
  };

  try {
    const n = workerCount();
    const seed = randomSeedString();
    for (let i = 0; i < n; i++) {
      const worker = new Worker(new URL("./variant-worker.js", import.meta.url), { type: "module" });
      panel.workers.push(worker);
      worker.onmessage = (event) => {
        const msg = event.data || {};
        if (settled) return;
        if (msg.type === "breakthrough") {
          acceptBreakthrough(msg);
          return;
        }
        if (msg.type === "error") {
          fail(msg.message || "Search failed.");
        }
      };
      worker.onerror = () => fail("A search worker failed to start.");
      worker.postMessage({
        type: "start",
        variant: panel.variant,
        seed,
        stream: i + 1,
        limitMs,
      });
    }
  } catch (err) {
    fail(err && err.message ? err.message : "Could not start the search.");
    return;
  }

  panel.stop.onclick = () => {
    if (settled) return;
    settled = true;
    const kept = best < 81 ? ` Best so far: ${best} clues.` : "";
    finishSearch(panel, `Search stopped.${kept}`);
  };

  if (limitMs > 0) {
    panel.limitTimer = setTimeout(() => {
      if (settled) return;
      settled = true;
      const kept = best < 81 ? ` Best found: ${best} clues.` : " No puzzle was verified.";
      finishSearch(panel, `Time limit reached.${kept}`);
    }, limitMs);
  }
}

for (const panel of Object.values(panels)) {
  panel.start.addEventListener("click", () => startSearch(panel));
  panel.copyText.addEventListener("click", async () => {
    const text = panel.puzzleString.textContent;
    if (!text) return;
    try {
      await copyText(text);
      flashButton(panel.copyText, "Copied");
      panel.status.textContent = "";
    } catch {
      panel.status.textContent = "Copy failed. Select the string to copy it.";
    }
  });
  panel.copyImage.addEventListener("click", async () => {
    if (!panel.puzzle) return;
    try {
      const name = panel.variant === "diagonal" ? "diagonal-puzzle.png" : "anti-diagonal-puzzle.png";
      const result = await copyGridImage(panel.puzzle, null, true, name);
      if (result.copied) {
        flashButton(panel.copyImage, "Copied");
        panel.status.textContent = "";
      } else {
        panel.status.textContent =
          "This browser cannot put images on the clipboard, so the puzzle image was downloaded.";
      }
    } catch {
      panel.status.textContent = "Could not copy the puzzle image.";
    }
  });
}

const chooser = document.getElementById("variant-chooser");
const classicPanel = document.getElementById("classic-panel");
const lede = document.getElementById("lede");
const eyebrow = document.getElementById("eyebrow");

const copy = {
  classic: {
    eyebrow: "Classic 9×9",
    lede:
      "Each generator searches from a random completed grid until it finds a puzzle with exactly 17 clues and one solution. Nothing is drawn from a stored catalogue. A search often takes between half a minute and two minutes.",
  },
  diagonal: {
    eyebrow: "Diagonal 9×9",
    lede:
      "Search for a diagonal Sudoku with as few givens as possible. Digits may not repeat on either main diagonal. The search keeps going until you stop it, and every better puzzle is checked for a unique solution before it is shown.",
  },
  anti: {
    eyebrow: "Anti-diagonal 9×9",
    lede:
      "Search for an anti-diagonal Sudoku with as few givens as possible. Each marked diagonal uses exactly three digits, and each of its three triplets is a permutation of those same three digits. The search keeps going until you stop it.",
  },
};

function showVariant(variant) {
  classicPanel.hidden = variant !== "classic";
  panels.diagonal.root.hidden = variant !== "diagonal";
  panels.anti.root.hidden = variant !== "anti";
  eyebrow.textContent = copy[variant].eyebrow;
  lede.textContent = copy[variant].lede;
  for (const button of chooser.querySelectorAll("button")) {
    const on = button.dataset.variant === variant;
    button.setAttribute("aria-pressed", on ? "true" : "false");
    button.classList.toggle("is-active", on);
  }
}

chooser.addEventListener("click", (event) => {
  const button = event.target.closest("button[data-variant]");
  if (!button) return;
  showVariant(button.dataset.variant);
});

showVariant("classic");
