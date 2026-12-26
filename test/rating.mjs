import fs from "node:fs";
import { verifyUnique, stringToPuzzle, puzzleToString } from "../js/solver.js";
import { verifyVariant, solutionFits } from "../js/variant.js";
import { RATING_MODE, formatRating, gridFromString, ratingMode, shouldDisplay } from "../js/rating.js";

const src = fs.readFileSync(new URL("../js/rating/simulation-worker.js", import.meta.url), "utf8");
const g = globalThis;
g.postMessage = () => {};
(0, eval)(src + "\n;globalThis.__rate = Vt; globalThis.__solve = be; globalThis.__variant = Gt;");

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
  if (variant === "gattai" || variant === "gattai-rectangle" || variant === "classic-16" || variant === "either-or" || variant === "extended" || variant === "disjoint-grids" || variant === "intersection_sum" || variant === "intersection_product" || variant === "intersection_pencilmark") {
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
