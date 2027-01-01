import fs from "node:fs";

const walkthrough = JSON.parse(fs.readFileSync(new URL("../data/kakuro/walkthrough.json", import.meta.url), "utf8"));
const solution = JSON.parse(fs.readFileSync(new URL("../data/kakuro/solution_digits.json", import.meta.url), "utf8"));
const html = fs.readFileSync(new URL("../kakuro.html", import.meta.url), "utf8");
const index = fs.readFileSync(new URL("../index.html", import.meta.url), "utf8");

function assert(cond, message) {
  if (!cond) throw new Error(message);
}

assert(html.includes('id="rules" hidden'), "kakuro rules start hidden");
assert(html.includes('id="step-slider"'), "step slider is missing");
assert(html.includes('id="prev-button"') && html.includes('id="next-button"'), "step buttons are missing");
assert(index.includes('href="kakuro.html"'), "Seventeen does not link to the Kakuro walkthrough");

const candidates = new Map();
const placed = new Map();
for (const [row, col] of walkthrough.whiteCells) candidates.set(`${row},${col}`, new Set([1, 2, 3, 4, 5, 6, 7, 8, 9]));

for (const [index, step] of walkthrough.steps.entries()) {
  assert(step.technique && step.explanation, `step ${index + 1} is missing its explanation`);
  for (const item of step.eliminated) {
    const marks = candidates.get(`${item.row},${item.col}`);
    for (const digit of item.digits) {
      assert(digit !== solution[item.row - 1][item.col - 1], `step ${index + 1} removes the solution digit at R${item.row}C${item.col}`);
      marks.delete(digit);
    }
    assert(marks.size > 0, `step ${index + 1} empties R${item.row}C${item.col}`);
  }
  for (const item of step.placed) {
    const id = `${item.row},${item.col}`;
    assert(item.digit === solution[item.row - 1][item.col - 1], `step ${index + 1} places the wrong digit at R${item.row}C${item.col}`);
    assert(candidates.get(id).has(item.digit), `step ${index + 1} places a removed digit at R${item.row}C${item.col}`);
    placed.set(id, item.digit);
    candidates.set(id, new Set([item.digit]));
  }
}

assert(placed.size === 209, `placed ${placed.size} cells`);
for (const [row, col] of walkthrough.whiteCells) {
  assert(placed.get(`${row},${col}`) === solution[row - 1][col - 1], `final board differs at R${row}C${col}`);
}

for (const run of walkthrough.runs) {
  const digits = run.cells.map(([row, col]) => placed.get(`${row},${col}`));
  assert(new Set(digits).size === digits.length, "a finished run repeats a digit");
  assert(digits.reduce((sum, digit) => sum + digit, 0) === run.sum, "a finished run misses its clue");
}

assert(walkthrough.summary.steps === walkthrough.steps.length, "summary step count is wrong");
const trialSteps = walkthrough.steps.filter((step) => step.technique === "Trial (contradiction)").length;
assert(walkthrough.summary.trialSteps === trialSteps, "trial step count is wrong");
assert(walkthrough.summary.previousTrialSteps === 45, "before/after trial count is missing");
assert(!walkthrough.steps.some((step) => step.technique === "Forcing chain" && step.explanation.startsWith("Assume ")), "a single-assumption step is still labelled as a forcing chain");
assert(html.includes('id="trial-note"'), "before/after note is missing");
console.log("kakuro walkthrough ok", walkthrough.summary.steps, "steps", trialSteps, "trials");
