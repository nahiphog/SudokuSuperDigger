import fs from "node:fs";
import { verifyUnique, stringToPuzzle, puzzleToString } from "../js/solver.js";
import { verifyVariant, solutionFits } from "../js/variant.js";
import { RATING_MODE, formatRating, gridFromString, ratingMode, shouldDisplay } from "../js/rating.js";

const src = fs.readFileSync(new URL("../js/rating/simulation-worker.js", import.meta.url), "utf8");
const g = globalThis;
g.postMessage = () => {};
(0, eval)(src + "\n;globalThis.__rate = Qt; globalThis.__solve = be; globalThis.__variant = Ft;");

const expectedInternal = {
  classic: "standard",
  diagonal: "diagonal",
  anti: "anti-diagonal",
  queen: "queen",
  dutch: "dutch-flatmates",
  pole: "pole",
  sums: "symmetric-sums",
  touchy: "touchy",
  quadro: "quadro",
  "one-of-each": "one-of-each",
  "double-diagonal": "double-diagonal",
  hashtag: "hashtag",
  "anti-king": "anti-king",
  "anti-knight": "anti-knight",
  "anti-king-and-anti-knight": "anti-king-and-anti-knight",
  "anti-knight-or-anti-king": "anti-knight-or-anti-king",
  entropy: "entropy",
  "anti-battenburg": "anti-battenburg",
  windoku: "windoku",
  "anti-windoku": "anti-windoku",
  "non-consecutive": "non-consecutive",
  "disjoint-groups": "disjoint",
};

for (const [variant, mode] of Object.entries(RATING_MODE)) {
  if (ratingMode(variant) !== mode) throw new Error("ratingMode mismatch for " + variant);
  if (variant === "gattai" || variant === "gattai-rectangle" || variant === "classic-16" || variant === "either-or" || variant === "extended" || variant === "disjoint-grids" || variant === "intersection_sum" || variant === "intersection_product" || variant === "intersection_pencilmark" || variant === "pencilmark" || variant === "pencilmark-2" || variant === "pencilmark-3" || variant === "sandwich" || variant === "edge-difference" || variant === "skyscraper" || variant === "x-sums" || variant === "sum-before-nine") {
    console.log("map", variant, mode, "-> walkthrough");
    continue;
  }
  const internal = g.__variant(mode);
  console.log("map", variant, mode, "->", internal);
  if (internal !== expectedInternal[variant]) {
    throw new Error(`${variant} mapped to ${internal}, expected ${expectedInternal[variant]}`);
  }
}

function rateText(puzzleText, solutionText, variant) {
  const rated = g.__rate(
    gridFromString(puzzleText),
    gridFromString(solutionText),
    g.__variant(ratingMode(variant)),
    {}
  );
  if (!rated || !rated.rating || !Number.isFinite(rated.score)) {
    throw new Error("rating failed for " + variant);
  }
  return rated;
}

const classicPuzzle = "..71....44....9.3...6..42.71..23.4.............4.16..57.58..3...2.4....88....19..";
const classicCheck = verifyUnique(stringToPuzzle(classicPuzzle));
if (!classicCheck.unique || !classicCheck.solution) throw new Error("classic test grid is not unique");
const classicRated = rateText(classicPuzzle, puzzleToString(classicCheck.solution), "classic");
console.log("classic test", formatRating(classicRated.rating, classicRated.score));
if (classicRated.rating !== "Hard" || classicRated.score !== 442) {
  throw new Error("classic test grid should rate Hard (442)");
}
const classicSolved = g.__solve(gridFromString(classicPuzzle), "classic", 2, false);
if (classicSolved.count !== 1) throw new Error("rating engine should find one classic solution");

const samples = {
  anti: {
    puzzle: "...7.........29....8.......9......48.5.....1.31......6.......9....25.........4...",
    solution: "293716485564829137781435629926173548457968312318542976145687293839251764672394851",
  },
  queen: {
    puzzle: "...........41.65....6..78..3...4.76.6..7.8..1.78.1...5..25..3....72.91...........",
    solution: "753892614984136572216457893321945768695728431478613925162574389537289146849361257",
  },
  dutch: {
    puzzle: "..39.........1....2..3..8...4...9....61...49....7...3...8..1..7....9.........41..",
    solution: "413978562856412973279365814342189756761523498985746231698251347134897625527634189",
  },
  pole: {
    puzzle: "...5.........69......2...3.......8.7...1.8...9.5.......7...4......98.........7...",
    solution: "148573296732869145659241738213496857467158329985732461576314982321985674894627513",
  },
  sums: {
    puzzle: "......2..7.4.3.....9.5.4...5.98.....6.3...7.4.....21.5...6.5.1.....7.6.3..8......",
    solution: "135789246784236951296514837519847362623951784847362195372695418951478623468123579",
  },
  touchy: {
    puzzle: ".39....6.......1............1...8.3...........4.6...9............1.......8....32.",
    solution: "439125768268734159157869243712958634896347512345612897523481976671293485984576321",
  },
};

async function wasmPuzzle(variant, file) {
  const bytes = fs.readFileSync(new URL(`../wasm/${file}`, import.meta.url));
  const t0 = Date.now();
  let best = null;
  let instance;
  ({ instance } = await WebAssembly.instantiate(bytes, {
    env: {
      host_now_ms: () => Date.now(),
      host_should_stop: () => (Date.now() - t0 >= 2500 ? 1 : 0),
      host_breakthrough: () => {
        const mem = new Uint8Array(instance.exports.memory.buffer);
        const puzzle = mem.slice(instance.exports.puzzle_ptr(), instance.exports.puzzle_ptr() + 81);
        best = [...puzzle].map((d) => (d ? String(d) : ".")).join("");
      },
    },
  }));
  instance.exports.run_search(1, 0, 1);
  if (!best) throw new Error("no puzzle from " + variant);
  return best;
}

samples.diagonal = { puzzle: await wasmPuzzle("diagonal", "search_diag.wasm") };
samples.quadro = { puzzle: await wasmPuzzle("quadro", "search_quadro.wasm") };
samples.classic = { puzzle: classicPuzzle, solution: puzzleToString(classicCheck.solution) };

for (const variant of ["classic", "diagonal", "anti", "queen", "dutch", "pole", "sums", "touchy", "quadro"]) {
  const sample = samples[variant];
  const puzzle = stringToPuzzle(sample.puzzle);
  const check = variant === "classic" ? verifyUnique(puzzle) : verifyVariant(variant, puzzle);
  const unique = variant === "classic" ? check.complete && check.unique && check.solution : check.ok;
  if (!unique) throw new Error(variant + " sample is not unique");
  const solution = puzzleToString(check.solution);
  if (sample.solution && sample.solution !== solution) {
    throw new Error(variant + " solution mismatch");
  }
  if (variant !== "classic" && !solutionFits(variant, puzzle, check.solution)) {
    throw new Error(variant + " solution does not fit");
  }
  const mode = ratingMode(variant);
  const solved = g.__solve(gridFromString(sample.puzzle), mode, 2, false);
  const engineSolution = solved.solution ? solved.solution.flat().join("") : "";
  console.log(variant, "engine", mode, "count", solved.count, "match", engineSolution === solution);
  if (solved.count !== 1 || engineSolution !== solution) {
    throw new Error(variant + " rating-engine solver did not match the mapped rules");
  }
  const rated = rateText(sample.puzzle, solution, variant);
  console.log(variant, formatRating(rated.rating, rated.score), "puzzle", sample.puzzle);
  if (variant === "pole") {
    if (rated.rating !== "Medium" || rated.score !== 880) {
      throw new Error("pole sample should rate Medium (880), got " + formatRating(rated.rating, rated.score));
    }
  } else if (rated.techniques.includes("Pole Position Start") || rated.techniques.includes("Pole Position - Entropic lines")) {
    throw new Error(variant + " rating must not use Pole Position Start or Entropic lines");
  }
}

const poleRegressionPuzzle = "............8.5..........3..3.4.9..........7..8.7.6.........84...2.3.6...........";
const poleRegressionSolution = "157963482923845761648271539736429158214358976589716324371692845892534617465187293";
const poleRegressionGrid = stringToPuzzle(poleRegressionPuzzle);
const poleRegressionCheck = verifyVariant("pole", poleRegressionGrid);
if (!poleRegressionCheck.ok || puzzleToString(poleRegressionCheck.solution) !== poleRegressionSolution) {
  throw new Error("pole regression puzzle is not the expected unique Pole Position grid");
}
if (!solutionFits("pole", poleRegressionGrid, poleRegressionCheck.solution)) {
  throw new Error("pole regression solution does not fit Pole Position");
}
const poleRegressionSolved = g.__solve(gridFromString(poleRegressionPuzzle), "pole-position", 2, false);
if (poleRegressionSolved.count !== 1 || poleRegressionSolved.solution.flat().join("") !== poleRegressionSolution) {
  throw new Error("rating engine did not recover the pole regression solution");
}
const poleRegressionRated = rateText(poleRegressionPuzzle, poleRegressionSolution, "pole");
console.log("pole regression", formatRating(poleRegressionRated.rating, poleRegressionRated.score));
if (poleRegressionRated.rating !== "Extreme" || poleRegressionRated.score !== 2484) {
  throw new Error("pole regression should rate Extreme (2484), got " + formatRating(poleRegressionRated.rating, poleRegressionRated.score));
}
const poleStartSteps = poleRegressionRated.walkthrough.filter((step) => step.technique === "Pole Position Start");
if (poleStartSteps.length !== 1) {
  throw new Error("Pole Position Start should occur exactly once, got " + poleStartSteps.length);
}
const poleStartRemoved = poleStartSteps[0].removed
  .map((item) => [item.cell, item.digit])
  .sort((a, b) => a[0] - b[0]);
const expectedPoleStart = [[1, 1], [2, 1], [9, 1], [10, 1], [18, 1]];
if (JSON.stringify(poleStartRemoved) !== JSON.stringify(expectedPoleStart)) {
  throw new Error("Pole Position Start removals mismatch: " + JSON.stringify(poleStartRemoved));
}
const poleTriplets = [[0, 1, 2], [3, 4, 5], [6, 7, 8], [0, 9, 18], [27, 36, 45], [54, 63, 72]];
const poleEntropicSteps = poleRegressionRated.walkthrough.filter((step) => step.technique === "Pole Position - Entropic lines");
if (poleEntropicSteps.length < 1) throw new Error("Pole Position - Entropic lines should occur at least once");
for (const step of poleEntropicSteps) {
  const triplet = poleTriplets.find((cells) => step.removed.every((item) => cells.includes(item.cell)));
  if (!triplet) throw new Error("Entropic lines step removed candidates outside one triplet");
  for (const item of step.removed) {
    if (Number(poleRegressionSolution[item.cell]) === item.digit) {
      throw new Error("Entropic lines removed a solution digit");
    }
  }
}
for (const [variant, mode] of Object.entries(expectedInternal)) {
  if (variant === "pole") continue;
  const rated = g.__rate(gridFromString(poleRegressionPuzzle), gridFromString(poleRegressionSolution), mode, {});
  if (rated.techniques.includes("Pole Position Start") || rated.techniques.includes("Pole Position - Entropic lines")) {
    throw new Error(variant + " must not use Pole Position Start or Entropic lines");
  }
}

if (!shouldDisplay({ clues: 10, score: 500 }, null)) throw new Error("first board should display");
if (!shouldDisplay({ clues: 9, score: 900 }, { clues: 10, score: 100 })) {
  throw new Error("fewer clues should display even with a higher score");
}
if (shouldDisplay({ clues: 10, score: 100 }, { clues: 10, score: 100 })) {
  throw new Error("equal score must not replace");
}
if (shouldDisplay({ clues: 10, score: 120 }, { clues: 10, score: 100 })) {
  throw new Error("higher score must not replace");
}
if (!shouldDisplay({ clues: 10, score: 90 }, { clues: 10, score: 100 })) {
  throw new Error("strictly lower score should replace");
}
if (shouldDisplay({ clues: 11, score: 1 }, { clues: 10, score: 100 })) {
  throw new Error("more clues must not replace");
}

console.log("rating checks passed");
