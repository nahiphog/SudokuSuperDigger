const boardEl = document.getElementById("board");
const statusEl = document.getElementById("load-status");
const controlsEl = document.getElementById("controls");
const slider = document.getElementById("step-slider");
const stepLabel = document.getElementById("step-label");
const stepTotal = document.getElementById("step-total");
const techniqueEl = document.getElementById("technique");
const explanationEl = document.getElementById("explanation");
const summaryEl = document.getElementById("summary");
const summaryList = document.getElementById("summary-list");
const rulesToggle = document.getElementById("rules-toggle");
const rules = document.getElementById("rules");

let data = null;
let stepIndex = 0;

function key(row, col) {
  return `${row},${col}`;
}

function replay(until) {
  const candidates = new Map();
  const placed = new Map();
  for (const [row, col] of data.whiteCells) {
    candidates.set(key(row, col), new Set([1, 2, 3, 4, 5, 6, 7, 8, 9]));
  }
  for (let i = 0; i < until; i++) {
    const step = data.steps[i];
    for (const item of step.eliminated) {
      const marks = candidates.get(key(item.row, item.col));
      for (const digit of item.digits) marks.delete(digit);
    }
    for (const item of step.placed) {
      const id = key(item.row, item.col);
      placed.set(id, item.digit);
      candidates.set(id, new Set([item.digit]));
    }
  }
  return { candidates, placed };
}

function clueMap() {
  const map = new Map();
  for (const clue of data.clueCells) map.set(key(clue.row, clue.col), clue);
  return map;
}

function render() {
  const { candidates, placed } = replay(stepIndex);
  const clues = clueMap();
  const step = stepIndex === 0 ? null : data.steps[stepIndex - 1];
  const hotCells = new Set((step?.cells || []).map((cell) => key(cell.row, cell.col)));
  const hotRuns = new Set(step?.runs || []);
  const runCells = new Set();
  for (const runIndex of hotRuns) {
    for (const [row, col] of data.runs[runIndex].cells) runCells.add(key(row, col));
  }

  boardEl.style.gridTemplateColumns = `repeat(${data.cols}, var(--k-cell))`;
  boardEl.replaceChildren();
  for (let row = 1; row <= data.rows; row++) {
    for (let col = 1; col <= data.cols; col++) {
      const cell = document.createElement("div");
      const mark = data.layout[row - 1][col - 1];
      const id = key(row, col);
      cell.className = "k-cell";
      cell.setAttribute("role", "gridcell");
      if (mark === " ") {
        cell.classList.add("k-outside");
      } else if (mark === "#") {
        cell.classList.add("k-black");
      } else if (mark === "C") {
        cell.classList.add("k-clue");
        const clue = clues.get(id);
        if (clue?.across != null) {
          const across = document.createElement("span");
          across.className = "k-across";
          across.textContent = String(clue.across);
          cell.append(across);
        }
        if (clue?.down != null) {
          const down = document.createElement("span");
          down.className = "k-down";
          down.textContent = String(clue.down);
          cell.append(down);
        }
      } else {
        cell.classList.add("k-white");
        if (runCells.has(id)) cell.classList.add("k-run");
        if (hotCells.has(id)) cell.classList.add("k-hot");
        if (placed.has(id)) {
          cell.classList.add("k-placed");
          cell.textContent = String(placed.get(id));
        } else {
          const marks = document.createElement("div");
          marks.className = "k-marks";
          const live = candidates.get(id);
          for (let digit = 1; digit <= 9; digit++) {
            const bit = document.createElement("span");
            bit.textContent = live.has(digit) ? String(digit) : "";
            marks.append(bit);
          }
          cell.append(marks);
        }
      }
      boardEl.append(cell);
    }
  }

  stepLabel.textContent = String(stepIndex);
  slider.value = String(stepIndex);
  if (!step) {
    techniqueEl.textContent = "Start";
    explanationEl.textContent = "The empty puzzle. Each white cell still has candidates 1 to 9.";
  } else {
    techniqueEl.textContent = step.technique;
    explanationEl.textContent = step.explanation;
  }
}

function setStep(next) {
  const max = data.steps.length;
  stepIndex = Math.max(0, Math.min(max, next));
  render();
}

rulesToggle.addEventListener("click", () => {
  const open = rules.hidden;
  rules.hidden = !open;
  rulesToggle.setAttribute("aria-expanded", open ? "true" : "false");
  rulesToggle.textContent = open ? "Hide rules ▴" : "Show rules ▾";
});

document.getElementById("first-button").addEventListener("click", () => setStep(0));
document.getElementById("prev-button").addEventListener("click", () => setStep(stepIndex - 1));
document.getElementById("next-button").addEventListener("click", () => setStep(stepIndex + 1));
document.getElementById("last-button").addEventListener("click", () => setStep(data.steps.length));
slider.addEventListener("input", () => setStep(Number(slider.value)));
document.addEventListener("keydown", (event) => {
  if (!data) return;
  if (event.key === "ArrowRight") setStep(stepIndex + 1);
  if (event.key === "ArrowLeft") setStep(stepIndex - 1);
  if (event.key === "Home") setStep(0);
  if (event.key === "End") setStep(data.steps.length);
});

const response = await fetch("data/kakuro/walkthrough.json");
if (!response.ok) {
  statusEl.textContent = "The walkthrough could not be loaded.";
} else {
  data = await response.json();
  statusEl.hidden = true;
  controlsEl.hidden = false;
  slider.max = String(data.steps.length);
  stepTotal.textContent = String(data.steps.length);
  summaryEl.hidden = false;
  const techniques = data.summary.techniques;
  for (const [name, count] of Object.entries(techniques)) {
    const item = document.createElement("li");
    item.textContent = `${name}: ${count}`;
    summaryList.append(item);
  }
  const trials = document.createElement("li");
  trials.textContent = `Trial-and-error steps: ${data.summary.trialSteps}`;
  summaryList.append(trials);
  const note = document.getElementById("trial-note");
  note.hidden = false;
  note.textContent = `Trial steps: ${data.summary.previousTrialSteps} → ${data.summary.trialSteps}.`;
  render();
}
