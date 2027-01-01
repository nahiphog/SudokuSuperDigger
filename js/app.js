import { clueCount, puzzleToString, stringToPuzzle, verifyUnique } from "./solver.js";
import { verifyVariant } from "./variant.js";
import { formatRating, ratingMode, shouldDisplay } from "./rating.js";
import {
  copyGridImage,
  copyText,
  flashButton,
  markKind,
  renderGattaiPuzzleGrid,
  renderGattaiSolutionGrid,
  renderPuzzleGrid,
  renderRectPuzzleGrid,
  renderRectSolutionGrid,
  renderClassic16PuzzleGrid,
  renderClassic16SolutionGrid,
  renderEitherOrPuzzleGrid,
  renderEitherOrSolutionGrid,
  renderExtendedPuzzleGrid,
  renderExtendedSolutionGrid,
  renderDisjointPuzzleGrid,
  renderDisjointSolutionGrid,
  renderIntersectionPuzzleGrid,
  renderIntersectionSolutionGrid,
  renderPencilmarkPuzzleGrid,
  renderPencilmarkSolutionGrid,
  renderEdgesPuzzleGrid,
  renderEdgesSolutionGrid,
  renderSeedGrid,
  renderSolutionGrid,
} from "./board.js";
import {
  gattaiClueCount,
  gattaiClueSplit,
  gattaiPuzzleToString,
  gattaiStringToPuzzle,
  isGattaiActive,
  verifyGattai,
} from "./gattai.js";
import {
  gattaiRectClueCount,
  gattaiRectClueSplit,
  gattaiRectPuzzleToString,
  gattaiRectStringToPuzzle,
  verifyGattaiRect,
} from "./gattai-rect.js";
import { analyzeStartingGrid, normalizeStartingGrid, startingGridLength } from "./seed.js";
import {
  classic16ClueCount,
  classic16PuzzleToString,
  classic16StringToPuzzle,
  verifyClassic16,
} from "./classic16.js";
import {
  eitherOrClueCount,
  eitherOrPuzzleToString,
  eitherOrSolutionToString,
  eitherOrStringToPuzzle,
  verifyEitherOr,
} from "./either-or.js";
import {
  extendedClueCount,
  extendedPuzzleToString,
  extendedStringToPuzzle,
  isExtendedBlack,
  verifyExtended,
} from "./extended.js";
import {
  disjointGridsClueCount,
  disjointGridsClueSplit,
  disjointGridsPuzzleToString,
  disjointGridsStringToPuzzle,
  verifyDisjointGrids,
} from "./disjoint-grids.js";
import {
  intersectionClueCount,
  intersectionMode,
  intersectionPuzzleToString,
  intersectionSolutionToString,
  intersectionStringToPuzzle,
  isIntersectionVariant,
  verifyIntersection,
} from "./intersection.js";
import {
  canonicalVariant,
  isPencilmarkVariant,
  pencilmarkClueCount,
  pencilmarkPuzzleToString,
  pencilmarkSeedFromString,
  pencilmarkSeedToString,
  pencilmarkSize,
  pencilmarkSolutionGrid,
  pencilmarkSolutionToString,
  pencilmarkStringToPuzzle,
  pencilmarkTitle,
  verifyPencilmark,
} from "./pencilmark.js";
import {
  edgesClueMax,
  edgesClueMin,
  edgesFourSided,
  edgesObjective,
  edgesPuzzleToString,
  edgesSolutionGrid,
  edgesSolutionToString,
  edgesStringToPuzzle,
  edgesTitle,
  isEdgesVariant,
  verifyEdges,
} from "./edges.js";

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
  puzzleGridB: document.getElementById("puzzle-grid-b"),
  solutionGridB: document.getElementById("solution-grid-b"),
  puzzleACaption: document.getElementById("puzzle-a-caption"),
  puzzleBCaption: document.getElementById("puzzle-b-caption"),
  solutionACaption: document.getElementById("solution-a-caption"),
  solutionBCaption: document.getElementById("solution-b-caption"),
  clueCount: document.getElementById("clue-count"),
  difficulty: document.getElementById("difficulty"),
  puzzleCaption: document.getElementById("puzzle-caption"),
  solutionCaption: document.getElementById("solution-caption"),
  puzzleString: document.getElementById("puzzle-string"),
  copyText: document.getElementById("copy-text-button"),
  copyImage: document.getElementById("copy-image-button"),
  verify: document.getElementById("verify"),
  stringLabel: document.getElementById("string-label"),
  rules: document.getElementById("rules"),
  title: document.getElementById("search-title"),
  seedInput: document.getElementById("start-grid"),
  seedGrid: document.getElementById("seed-grid"),
  seedClear: document.getElementById("clear-seed-button"),
  seedHint: document.getElementById("seed-hint"),
  seedError: document.getElementById("seed-error"),
  seedNote: document.getElementById("seed-note"),
  workers: [],
  puzzle: null,
  solution: null,
};

const variantSelect = document.getElementById("variant-select");
const lede = document.getElementById("lede");
const eyebrow = document.getElementById("eyebrow");
const aboutButton = document.getElementById("about-button");
const aboutDialog = document.getElementById("about-dialog");
const aboutClose = document.getElementById("about-close");
const rulesToggle = document.getElementById("rules-toggle");
const RULES_OPEN_KEY = "seventeen-rules-open";

function readRulesOpen() {
  try {
    return localStorage.getItem(RULES_OPEN_KEY) === "1";
  } catch {
    return false;
  }
}

function writeRulesOpen(open) {
  try {
    localStorage.setItem(RULES_OPEN_KEY, open ? "1" : "0");
  } catch {
    // Ignore storage failures and keep the in-page choice.
  }
}

function setRulesOpen(open) {
  panel.rules.hidden = !open;
  rulesToggle.setAttribute("aria-expanded", open ? "true" : "false");
  rulesToggle.textContent = open ? "Hide rules ▴" : "Show rules ▾";
}

function openAbout() {
  if (typeof aboutDialog.showModal === "function") aboutDialog.showModal();
  else aboutDialog.setAttribute("open", "");
  aboutClose.focus();
}

function closeAbout() {
  if (typeof aboutDialog.close === "function") aboutDialog.close();
  else aboutDialog.removeAttribute("open");
  aboutButton.focus();
}

let variant = "classic";
let seedCells = new Uint8Array(81);
let seedEdges = { grid: new Uint8Array(81), clues: new Int16Array(36).fill(-1) };
let seedSelected = 0;
let seedSyncing = false;
let seedAwaitingOnes = false;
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
  "classic-16": {
    eyebrow: "Classic 16×16",
    title: "Classic 16×16 search",
    lede:
      "Search for a Classic 16×16 Sudoku with as few givens as possible. Each row, column, and 4×4 box contains the numbers 1 to 16 once. The search evolves puzzles by the sum of squared candidate counts, changes the puzzle and its solution together, and uses a bounded exact check to rescue near-misses. It keeps going until you press Stop.",
    rules:
      "Classic 16×16 rules: each row, column, and 4×4 box contains the numbers 1 to 16 once.",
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
  "one-of-each": {
    eyebrow: "One of each 9×9",
    title: "One of each search",
    lede:
      "Search for a One of each Sudoku with as few givens as possible. One diagonal has no repeated digit, and the other diagonal uses three digits that each appear three times. The search keeps going until you press Stop.",
    rules:
      "Normal sudoku rules apply. Also, digits along one diagonal cannot repeat, while digits along the other diagonal each appear three times. It is up to the solver to determine which diagonal follows which rule.",
  },
  "double-diagonal": {
    eyebrow: "Double Diagonal 9×9",
    title: "Double Diagonal search",
    lede:
      "Search for a Double Diagonal Sudoku with as few givens as possible. Each grey diagonal contains eight distinct numbers. The search keeps going until you press Stop.",
    rules: "Normal sudoku rules apply. Also, each of the four grey diagonals contains eight distinct numbers.",
  },
  hashtag: {
    eyebrow: "Hashtag 9×9",
    title: "Hashtag search",
    lede:
      "Search for a Hashtag Sudoku with as few givens as possible. Digits along each indicated diagonal cannot repeat. The search keeps going until you press Stop.",
    rules: "Normal sudoku rules apply. Also, digits along each of the four indicated diagonals cannot repeat.",
  },
  "anti-king": {
    eyebrow: "Anti-King 9×9",
    title: "Anti-King search",
    lede:
      "Search for an Anti-King Sudoku with as few givens as possible. Digits in diagonally adjacent cells cannot be the same. The search keeps going until you press Stop.",
    rules: "Normal sudoku rules apply. Digits in diagonally adjacent cells cannot be the same.",
  },
  "anti-knight": {
    eyebrow: "Anti-Knight 9×9",
    title: "Anti-Knight search",
    lede:
      "Search for an Anti-Knight Sudoku with as few givens as possible. Cells a knight's move apart cannot contain the same digit. The search keeps going until you press Stop.",
    rules: "Normal sudoku rules apply. Cells separated by a (chess) knight's move cannot contain the same digit.",
  },
  "anti-king-and-anti-knight": {
    eyebrow: "Anti-King and Anti-Knight 9×9",
    title: "Anti-King and Anti-Knight search",
    lede:
      "Search for an Anti-King and Anti-Knight Sudoku with as few givens as possible. Both chess rules apply. The search keeps going until you press Stop.",
    rules:
      "Normal sudoku rules apply. Digits in diagonally adjacent cells cannot be the same. Also, cells separated by a (chess) knight's move cannot contain the same digit.",
  },
  "anti-knight-or-anti-king": {
    eyebrow: "Anti-Knight or Anti-King 9×9",
    title: "Anti-Knight or Anti-King search",
    lede:
      "Search for an Anti-Knight or Anti-King Sudoku with as few givens as possible. Exactly one of the two chess rules applies. The search keeps going until you press Stop.",
    rules:
      "Normal sudoku rules apply. Exactly one of the following two rules is true: (i) diagonally adjacent cells cannot contain the same digit, (ii) cells separated by a chess knight's move cannot contain the same digit. It is up to the solver to determine which of the two rules applies.",
  },
  entropy: {
    eyebrow: "Entropy 9×9",
    title: "Entropy search",
    lede:
      "Search for an Entropy Sudoku with as few givens as possible. Every 2×2 set of cells contains a low digit, a medium digit, and a high digit. The search keeps going until you press Stop.",
    rules:
      "Normal sudoku rules apply. Also, every 2x2 set of cells in the grid must contain at least one high digit (789), one medium digit (456), and one low digit (123).",
  },
  "anti-battenburg": {
    eyebrow: "Anti-Battenburg 9×9",
    title: "Anti-Battenburg search",
    lede:
      "Search for an Anti-Battenburg Sudoku with as few givens as possible. In every 2×2 box, the two diagonals cannot be odd-odd and even-even together. The search keeps going until you press Stop.",
    rules: "Normal sudoku rules apply. In every 2x2 box, the two diagonals cannot simultaneously be odd-odd and even-even.",
  },
  windoku: {
    eyebrow: "Windoku 9×9",
    title: "Windoku search",
    lede:
      "Search for a Windoku Sudoku with as few givens as possible. Each shaded region contains the digits 1 through 9 once. The search keeps going until you press Stop.",
    rules: "Normal sudoku rules apply. Also, the digits 1 through 9 must each appear exactly once in each shaded region.",
  },
  "anti-windoku": {
    eyebrow: "Anti-Windoku 9×9",
    title: "Anti-Windoku search",
    lede:
      "Search for an Anti-Windoku Sudoku with as few givens as possible. Each shaded region contains exactly four distinct digits. The search keeps going until you press Stop.",
    rules: "Normal sudoku rules apply. In addition, each shaded region contains exactly four distinct digits.",
  },
  "non-consecutive": {
    eyebrow: "Non-consecutive 9×9",
    title: "Non-consecutive search",
    lede:
      "Search for a Non-consecutive Sudoku with as few givens as possible. Orthogonally adjacent cells cannot hold consecutive numbers. The search keeps going until you press Stop.",
    rules: "Normal sudoku rules apply. Numbers placed in orthogonally adjacent cells must not be consecutive.",
  },
  "disjoint-groups": {
    eyebrow: "Disjoint groups 9×9",
    title: "Disjoint groups search",
    lede:
      "Search for a Disjoint groups Sudoku with as few givens as possible. Cells in the same relative position of each 3×3 box contain the digits 1 to 9 once. The search keeps going until you press Stop.",
    rules:
      "Normal sudoku rules apply. Also, cells in the same relative position of each 3×3 box form a disjoint group, which must contain the digits 1-9 without repeats.",
  },
  gattai: {
    eyebrow: "Overlapping",
    title: "Gattai slide search",
    lede:
      "Search for a Gattai slide Sudoku with as few givens as possible. Two 9×9 grids share a 6×6 center. The search keeps going until you press Stop.",
    rules:
      "Two overlapping 9×9 Sudoku grids sharing a 6×6 center (126 active cells). Normal sudoku rules apply independently to both 9×9 grids.",
  },
  "gattai-rectangle": {
    eyebrow: "Overlapping",
    title: "Gattai rectangle search",
    lede:
      "Search for a Gattai rectangle Sudoku with as few givens as possible. Two 9×9 grids share a 6×9 band. The search keeps going until you press Stop.",
    rules:
      "Two overlapping 9×9 Sudoku grids on a 12×9 board (108 active cells), sharing rows 4 through 9. Normal sudoku rules apply independently to both 9×9 grids.",
  },
  extended: {
    eyebrow: "Overlapping",
    title: "Extended search",
    lede:
      "Search for an Extended Sudoku with as few givens as possible. The 12×12 board has 12 active 3×3 boxes and four black boxes. The search keeps going until you press Stop.",
    rules:
      "Extended Sudoku Version 2: 12 rows, 12 columns, and 12 active 3×3 boxes each contain the digits 1 to 9 once. The four black 3×3 boxes sit at rows 1–3 columns 10–12, rows 4–6 columns 4–6, rows 7–9 columns 7–9, and rows 10–12 columns 1–3.",
  },
  "disjoint-grids": {
    eyebrow: "Overlapping",
    title: "Disjoint Grids search",
    lede:
      "Search for a Disjoint Grids Sudoku with as few givens as possible across both grids. Grid A and Grid B are each classic 9×9 Sudoku, and matching cells cannot hold the same digit. The search keeps going until you press Stop.",
    rules:
      "Two 9×9 classic Sudoku grids, Grid A and Grid B. Each row, column, and 3×3 box contains the digits 1 to 9 once. For every position (r, c), A[r,c] is different from B[r,c]. The clue count is the total of both grids.",
  },
  "either-or": {
    eyebrow: "Miscellaneous",
    title: "Either Or search",
    lede:
      "Search for an Either Or Sudoku with as few border clues as possible. There are no cell givens. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules, with no cell givens. A border clue between two adjacent cells requires that digit to appear in at least one of those two cells.",
  },
  intersection_sum: {
    eyebrow: "Intersection",
    title: "Intersection Sums search",
    lede:
      "Search for an Intersection Sums Sudoku with as few clues as possible. There are no cell givens. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules, with no cell givens. A clue in a cell is the sum of the digits in the orthogonally adjacent cells. The clue cell itself is not part of that sum.",
  },
  intersection_product: {
    eyebrow: "Intersection",
    title: "Intersection Products search",
    lede:
      "Search for an Intersection Products Sudoku with as few clues as possible. There are no cell givens. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules, with no cell givens. A clue in a cell is the product of the digits in the orthogonally adjacent cells. The clue cell itself is not part of that product.",
  },
  intersection_pencilmark: {
    eyebrow: "Intersection",
    title: "Intersection Pencilmarks search",
    lede:
      "Search for an Intersection Pencilmarks Sudoku with as few clues as possible. There are no cell givens. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules, with no cell givens. A clue in a cell lists the digits of the orthogonally adjacent cells, written in ascending order. The clue cell itself is not included.",
  },
  "pencilmark-2": {
    eyebrow: "Miscellaneous",
    title: "Pencilmark 2 search",
    lede:
      "Search for a Pencilmark 2 Sudoku with as few marked cells as possible. Each marked cell holds exactly 2 candidates. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules. A cell is either empty or marked with exactly 2 candidates, and the solution digit must be one of those candidates. The puzzle must have a unique solution under those marks.",
  },
  "pencilmark-3": {
    eyebrow: "Miscellaneous",
    title: "Pencilmark 3 search",
    lede:
      "Search for a Pencilmark 3 Sudoku with as few marked cells as possible. Each marked cell holds exactly 3 candidates. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules. A cell is either empty or marked with exactly 3 candidates, and the solution digit must be one of those candidates. The puzzle must have a unique solution under those marks.",
  },
  sandwich: {
    eyebrow: "Edges",
    title: "Sandwich search",
    lede:
      "Search for a Sandwich Sudoku with as few inside givens and outside clues as possible. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules. A left clue is the sum of the digits strictly between 1 and 9 in that row. A top clue is the same sum for that column. A clue of 0 means 1 and 9 are adjacent. A missing outside clue imposes no constraint.",
  },
  "edge-difference": {
    eyebrow: "Edges",
    title: "Edge difference search",
    lede:
      "Search for an Edge difference Sudoku with as few inside givens and outside clues as possible. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules. A left clue is the absolute difference of the first and last digits of that row. A top clue is the absolute difference of the first and last digits of that column. Clues range from 1 to 8. A missing outside clue imposes no constraint.",
  },
  skyscraper: {
    eyebrow: "Edges",
    title: "Skyscraper search",
    lede:
      "Search for a Skyscraper Sudoku with as few inside givens and outside clues as possible. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules. Each digit is a building of that height. An outside clue counts the buildings visible from that side, because a taller building hides shorter ones behind it. Clues range from 1 to 9 and may appear on all four sides. A missing outside clue imposes no constraint.",
  },
  "x-sums": {
    eyebrow: "Edges",
    title: "X-sums search",
    lede:
      "Search for an X-sums Sudoku with as few inside givens and outside clues as possible. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules. An outside clue is the sum of the first X digits seen from that side, where X is the first digit and that digit is included in the sum. Clues range from 1 to 45 and may appear on all four sides. A missing outside clue imposes no constraint.",
  },
  "sum-before-nine": {
    eyebrow: "Edges",
    title: "Sum before nine search",
    lede:
      "Search for a Sum before nine Sudoku with as few inside givens and outside clues as possible. The search keeps going until you press Stop.",
    rules:
      "Normal Sudoku rules. An outside clue is the sum of the digits before the 9, seen from that side. The 9 itself is not included. Clues range from 0 to 36: 0 means the 9 is first. A missing outside clue imposes no constraint, and 0 is distinct from a missing clue.",
  },
};

function isSlide() {
  return variant === "gattai";
}

function isRect() {
  return variant === "gattai-rectangle";
}

function isClassic16() {
  return variant === "classic-16";
}

function isEitherOr() {
  return variant === "either-or";
}

function isExtended() {
  return variant === "extended";
}

function isDisjointGrids() {
  return variant === "disjoint-grids";
}

function isIntersection() {
  return isIntersectionVariant(variant);
}

function isPencilmark() {
  return isPencilmarkVariant(variant);
}

function isEdges() {
  return isEdgesVariant(variant);
}

function clueCap() {
  if (isClassic16()) return 256;
  if (isDisjointGrids()) return 162;
  if (isEitherOr()) return 144;
  if (isExtended()) return 108;
  if (isSlide()) return 126;
  if (isRect()) return 108;
  if (isEdges()) return 117;
  return 81;
}

function boardLength() {
  if (isClassic16()) return 256;
  if (isDisjointGrids()) return 162;
  if (isSlide() || isEitherOr() || isExtended()) return 144;
  if (isRect()) return 108;
  return 81;
}

function solutionLength() {
  if (isEitherOr() || isIntersection() || isPencilmark()) return 81;
  return boardLength();
}

function parseBoard(text) {
  if (isClassic16()) return classic16StringToPuzzle(text);
  if (isEitherOr()) return eitherOrStringToPuzzle(text);
  if (isExtended()) return extendedStringToPuzzle(text);
  if (isDisjointGrids()) return disjointGridsStringToPuzzle(text);
  if (isIntersection()) return intersectionStringToPuzzle(text, intersectionMode(variant));
  if (isPencilmark()) return pencilmarkStringToPuzzle(text, pencilmarkSize(variant));
  if (isEdges()) return edgesStringToPuzzle(text, variant);
  if (isSlide()) return gattaiStringToPuzzle(text);
  if (isRect()) return gattaiRectStringToPuzzle(text);
  return stringToPuzzle(text);
}

function boardString(puzzle) {
  if (isClassic16()) return classic16PuzzleToString(puzzle);
  if (isEitherOr()) return eitherOrPuzzleToString(puzzle);
  if (isExtended()) return extendedPuzzleToString(puzzle);
  if (isDisjointGrids()) return disjointGridsPuzzleToString(puzzle);
  if (isIntersection()) return intersectionPuzzleToString(puzzle);
  if (isPencilmark()) return pencilmarkPuzzleToString(puzzle);
  if (isEdges()) return edgesPuzzleToString(puzzle);
  if (isSlide()) return gattaiPuzzleToString(puzzle);
  if (isRect()) return gattaiRectPuzzleToString(puzzle);
  return puzzleToString(puzzle);
}

function solutionString(solution) {
  if (isEitherOr()) return eitherOrSolutionToString(solution);
  if (isIntersection()) return intersectionSolutionToString(solution);
  if (isPencilmark()) return pencilmarkSolutionToString(solution);
  if (isEdges()) return edgesSolutionToString(solution);
  return boardString(solution);
}

function countBoardClues(puzzle) {
  if (isClassic16()) return classic16ClueCount(puzzle);
  if (isEitherOr()) return eitherOrClueCount(puzzle);
  if (isExtended()) return extendedClueCount(puzzle);
  if (isDisjointGrids()) return disjointGridsClueCount(puzzle);
  if (isIntersection()) return intersectionClueCount(puzzle);
  if (isPencilmark()) return pencilmarkClueCount(puzzle);
  if (isEdges()) return edgesObjective(puzzle.grid, puzzle.clues, variant);
  if (isSlide()) return gattaiClueCount(puzzle);
  if (isRect()) return gattaiRectClueCount(puzzle);
  return clueCount(puzzle);
}

function hasBest() {
  return best < clueCap();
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

function formatElapsed(ms) {
  const seconds = ms / 1000;
  if (seconds < 10) return `${seconds.toFixed(2)} s`;
  return `${seconds.toFixed(1)} s`;
}

function markDiagonals() {
  return markKind(variant);
}

function verifyPuzzle(puzzle) {
  if (isClassic16()) return verifyClassic16(puzzle);
  if (isEitherOr()) return verifyEitherOr(puzzle);
  if (isExtended()) return verifyExtended(puzzle);
  if (isDisjointGrids()) return verifyDisjointGrids(puzzle);
  if (isIntersection()) return verifyIntersection(puzzle, intersectionMode(variant));
  if (isPencilmark()) return verifyPencilmark(puzzle, pencilmarkSize(variant));
  if (isEdges()) return verifyEdges(puzzle, variant);
  if (isSlide()) return verifyGattai(puzzle);
  if (isRect()) return verifyGattaiRect(puzzle);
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
  const puzzle = parseBoard(puzzleStr);
  panel.puzzle = puzzle;
  panel.solution = check.solution;
  if (isSlide()) {
    renderGattaiPuzzleGrid(panel.puzzleGrid, puzzle);
    renderGattaiSolutionGrid(panel.solutionGrid, puzzle, check.solution);
    const split = gattaiClueSplit(puzzle);
    panel.clueCount.textContent = `${check.clues} clues · Grid 1 ${split.g1} · overlap ${split.overlap} · Grid 2 ${split.g2}`;
    panel.puzzleCaption.textContent = "Gattai slide puzzle";
    panel.solutionCaption.textContent = "Gattai slide solution";
  } else if (isClassic16()) {
    renderClassic16PuzzleGrid(panel.puzzleGrid, puzzle);
    renderClassic16SolutionGrid(panel.solutionGrid, puzzle, check.solution);
    panel.clueCount.textContent = `${check.clues} clues`;
    panel.puzzleCaption.textContent = "Classic 16×16 puzzle";
    panel.solutionCaption.textContent = "Classic 16×16 solution";
  } else if (isEitherOr()) {
    renderEitherOrPuzzleGrid(panel.puzzleGrid, puzzle);
    renderEitherOrSolutionGrid(panel.solutionGrid, puzzle, check.solution);
    panel.clueCount.textContent = `${check.clues} border clues`;
    panel.puzzleCaption.textContent = "Either Or puzzle";
    panel.solutionCaption.textContent = "Either Or solution";
  } else if (isExtended()) {
    renderExtendedPuzzleGrid(panel.puzzleGrid, puzzle);
    renderExtendedSolutionGrid(panel.solutionGrid, puzzle, check.solution);
    panel.clueCount.textContent = `${check.clues} clues`;
    panel.puzzleCaption.textContent = "Extended puzzle";
    panel.solutionCaption.textContent = "Extended solution";
  } else if (isIntersection()) {
    renderIntersectionPuzzleGrid(panel.puzzleGrid, puzzle);
    renderIntersectionSolutionGrid(panel.solutionGrid, puzzle, check.solution);
    panel.clueCount.textContent = `${check.clues} clues`;
    panel.puzzleCaption.textContent = `${copy[variant].title.replace(" search", "")} puzzle`;
    panel.solutionCaption.textContent = `${copy[variant].title.replace(" search", "")} solution`;
  } else if (isPencilmark()) {
    renderPencilmarkPuzzleGrid(panel.puzzleGrid, puzzle);
    renderPencilmarkSolutionGrid(panel.solutionGrid, puzzle, check.solution);
    panel.clueCount.textContent = `${check.clues} marked cells`;
    panel.puzzleCaption.textContent = `${pencilmarkTitle(variant)} puzzle`;
    panel.solutionCaption.textContent = `${pencilmarkTitle(variant)} solution`;
  } else if (isEdges()) {
    renderEdgesPuzzleGrid(panel.puzzleGrid, puzzle, variant);
    renderEdgesSolutionGrid(panel.solutionGrid, puzzle, check.solution, variant);
    panel.clueCount.textContent = `${check.clues} clues · ${check.inside} inside + ${check.outside} outside`;
    panel.puzzleCaption.textContent = `${edgesTitle(variant)} puzzle`;
    panel.solutionCaption.textContent = `${edgesTitle(variant)} solution`;
  } else if (isDisjointGrids()) {
    renderDisjointPuzzleGrid(panel.puzzleGrid, puzzle, 0);
    renderDisjointPuzzleGrid(panel.puzzleGridB, puzzle, 81);
    renderDisjointSolutionGrid(panel.solutionGrid, puzzle, check.solution, 0);
    renderDisjointSolutionGrid(panel.solutionGridB, puzzle, check.solution, 81);
    const split = disjointGridsClueSplit(puzzle);
    panel.clueCount.textContent = `${check.clues} clues · Total (${split.a} + ${split.b})`;
    panel.puzzleCaption.textContent = "Puzzle Grid A & Puzzle Grid B";
    panel.solutionCaption.textContent = "Solution Grid A & Solution Grid B";
  } else if (isRect()) {
    renderRectPuzzleGrid(panel.puzzleGrid, puzzle);
    renderRectSolutionGrid(panel.solutionGrid, puzzle, check.solution);
    const split = gattaiRectClueSplit(puzzle);
    panel.clueCount.textContent = `${check.clues} clues · top ${split.top} · overlap ${split.overlap} · bottom ${split.bottom}`;
    panel.puzzleCaption.textContent = "Gattai rectangle puzzle";
    panel.solutionCaption.textContent = "Gattai rectangle solution";
  } else {
    panel.puzzleCaption.textContent = "Puzzle";
    panel.solutionCaption.textContent = "Solution";
    renderPuzzleGrid(panel.puzzleGrid, puzzle, markDiagonals());
    renderSolutionGrid(panel.solutionGrid, puzzle, check.solution, markDiagonals());
    panel.clueCount.textContent = `${check.clues} clues`;
  }
  panel.difficulty.textContent = formatRating(rating.rating, rating.score);
  panel.puzzleString.textContent = puzzleStr;
  panel.verify.textContent =
    `Verified on this page: ${check.clues} ${isEitherOr() ? "border clues" : isIntersection() ? "clues" : isPencilmark() ? "marked cells" : isEdges() ? "clues" : "givens"}, ${check.solutions} solution, ${formatRating(rating.rating, rating.score)}.`;
  panel.result.hidden = false;
  renderBreakthroughs();
}

function setSearching(on) {
  searching = on;
  panel.start.disabled = on;
  panel.stop.disabled = !on;
  panel.progress.hidden = !on;
  panel.seedInput.disabled = on;
  panel.seedClear.disabled = on;
  panel.seedGrid.setAttribute("aria-disabled", on ? "true" : "false");
  panel.seedGrid.tabIndex = on ? -1 : 0;
  variantSelect.disabled = on;
  if (on) panel.status.textContent = "";
}

function updateSeedPlaceholder() {
  const length = startingGridLength(variant);
  panel.seedInput.placeholder = isClassic16()
    ? "Paste 256 tokens for Classic 16×16. Use 1–16 for givens and . or 0 for empty cells."
    : isEitherOr()
      ? "Paste 144 characters for Either Or. Use 1–9 for border clues and 0 for empty borders."
      : isIntersection()
        ? "Paste 81 comma-separated clues. Use 0 for a blank cell."
      : isPencilmark()
        ? `Paste 81 comma-separated marks. Use . for an empty cell, or exactly ${pencilmarkSize(variant)} digits in a marked cell. A completed 81-digit solution can also seed the search.`
      : isEdges()
        ? "Paste the inside grid, then left, top, right, and bottom clues. Use . for an empty cell or a missing clue. A completed 81-digit solution can also seed the search."
      : isDisjointGrids()
        ? "Paste 162 characters: Grid A, then Grid B. Use 1–9 for givens and . or 0 for empty cells."
        : `Paste ${length} characters for this variant. Use 1–9 for givens and . or 0 for empty cells.`;
  if (panel.seedHint) {
    panel.seedHint.textContent = isClassic16()
      ? "Click a cell and type 1–9, or type 0–6 right after 1 to enter 10–16. Backspace, Delete, or . clears a cell."
      : isEitherOr()
        ? "Click a border and type 1–9, or paste a 144-character string. Backspace, Delete, 0, or . clears a border."
        : isIntersection()
          ? "Click a cell and type the clue digits, or paste 81 comma-separated clues. Backspace deletes a digit. Delete, 0, or . clears a cell."
        : isPencilmark()
          ? `Click a cell and type up to ${pencilmarkSize(variant)} candidate digits, or paste 81 comma-separated marks. Typing a digit again removes it. Backspace, Delete, 0, or . clears a cell.`
        : isEdges()
          ? "Click a cell or an outside clue and type its digits, or paste the puzzle string. Backspace deletes a clue digit. Delete or . clears the selected cell or clue."
        : isExtended()
          ? "Click an active cell and type 1–9, or paste a string. Black boxes cannot be edited. Backspace, Delete, 0, or . clears a cell."
          : isDisjointGrids()
            ? "Click a cell on Grid A or Grid B and type 1–9, or paste a 162-character string. Backspace, Delete, 0, or . clears a cell."
            : "Click a cell and type 1–9, or paste a string. Backspace, Delete, 0, or . clears a cell.";
  }
}

function seedIsActive(index) {
  if (isEdges()) {
    if (index >= 0 && index < 81) return true;
    if (index >= 81 && index < 99) return true;
    return edgesFourSided(variant) && index >= 99 && index < 117;
  }
  if (isEitherOr()) return index >= 0 && index < 144;
  if (isExtended()) return !isExtendedBlack(index);
  return !isSlide() || isGattaiActive(index);
}

function seedColumns() {
  if (isClassic16()) return 16;
  if (isSlide() || isExtended()) return 12;
  return 9;
}

function seedHasDigits() {
  if (isEdges()) {
    for (let i = 0; i < 81; i++) if (seedEdges.grid[i]) return true;
    for (let i = 0; i < 36; i++) if (seedEdges.clues[i] >= 0) return true;
    return false;
  }
  for (let i = 0; i < seedCells.length; i++) if (seedCells[i]) return true;
  return false;
}

function seedString() {
  if (isClassic16()) return classic16PuzzleToString(seedCells);
  if (isEitherOr()) return eitherOrPuzzleToString(seedCells);
  if (isExtended()) return extendedPuzzleToString(seedCells);
  if (isDisjointGrids()) return disjointGridsPuzzleToString(seedCells);
  if (isIntersection()) return intersectionPuzzleToString(seedCells);
  if (isPencilmark()) return pencilmarkSeedToString(seedCells);
  if (isEdges()) return edgesPuzzleToString(seedEdges);
  let text = "";
  for (let i = 0; i < seedCells.length; i++) text += seedCells[i] ? String(seedCells[i]) : ".";
  return text;
}

function renderSeed() {
  const limit = isEdges() ? 117 : seedCells.length;
  if (seedSelected < 0 || seedSelected >= limit || !seedIsActive(seedSelected)) {
    seedSelected = 0;
    while (seedSelected < limit && !seedIsActive(seedSelected)) seedSelected++;
  }
  renderSeedGrid(panel.seedGrid, isEdges() ? seedEdges : seedCells, variant, seedSelected);
}

function writeSeedText() {
  seedSyncing = true;
  panel.seedInput.value = seedHasDigits() ? seedString() : "";
  seedSyncing = false;
}

function emptySeedCells() {
  return isIntersection() || isPencilmark() ? new Uint16Array(81) : new Uint8Array(boardLength());
}

function emptyEdgesSeed() {
  return { grid: new Uint8Array(81), clues: new Int16Array(36).fill(-1) };
}

function clearSeed() {
  seedCells = emptySeedCells();
  seedEdges = emptyEdgesSeed();
  seedSelected = 0;
  panel.seedError.textContent = "";
  panel.seedNote.textContent = "";
  writeSeedText();
  renderSeed();
}

function resetSeedBoard() {
  if (isEdges()) {
    seedEdges = emptyEdgesSeed();
    seedSelected = 0;
    writeSeedText();
    renderSeed();
    return;
  }
  const length = boardLength();
  if (seedCells.length !== length || ((isIntersection() || isPencilmark()) && !(seedCells instanceof Uint16Array))) {
    seedCells = emptySeedCells();
    seedSelected = 0;
    writeSeedText();
  }
  renderSeed();
}

function applySeedText(raw) {
  if (isEdges()) {
    const text = String(raw || "").trim();
    if (!text) {
      seedEdges = emptyEdgesSeed();
      renderSeed();
      return;
    }
    if (edgesSolutionGrid(text)) return;
    try {
      seedEdges = edgesStringToPuzzle(text, variant);
      renderSeed();
    } catch {
      // Keep the current cells until the pasted text is a complete Edges string.
    }
    return;
  }
  if (isClassic16()) {
    if (!String(raw || "").trim()) {
      seedCells = new Uint8Array(256);
      renderSeed();
      return;
    }
    try {
      seedCells = classic16StringToPuzzle(raw);
      renderSeed();
    } catch {
      // Keep the current cells until the pasted text is a complete 16×16 grid.
    }
    return;
  }
  if (isIntersection()) {
    if (!String(raw || "").trim()) {
      seedCells = new Uint16Array(81);
      renderSeed();
      return;
    }
    try {
      seedCells = intersectionStringToPuzzle(raw, intersectionMode(variant));
      renderSeed();
    } catch {
      // Keep the current cells until the pasted text is a complete clue string.
    }
    return;
  }
  if (isPencilmark()) {
    if (!String(raw || "").trim()) {
      seedCells = new Uint16Array(81);
      renderSeed();
      return;
    }
    if (pencilmarkSolutionGrid(raw)) return;
    try {
      seedCells = pencilmarkSeedFromString(raw, pencilmarkSize(variant));
      renderSeed();
    } catch {
      // Keep the current cells until the pasted text is a complete mark string.
    }
    return;
  }
  if (isEitherOr()) {
    const text = normalizeStartingGrid(raw);
    if (!text) {
      seedCells = new Uint8Array(144);
      renderSeed();
      return;
    }
    if (text.length !== 144) return;
    try {
      seedCells = eitherOrStringToPuzzle(text);
      renderSeed();
    } catch {
      // Keep the current borders until the pasted text is a complete Either Or string.
    }
    return;
  }
  const text = normalizeStartingGrid(raw);
  if (!text) {
    seedCells = new Uint8Array(boardLength());
    renderSeed();
    return;
  }
  if (text.length !== boardLength()) return;
  for (const ch of text) {
    if (ch !== "." && ch !== "0" && (ch < "1" || ch > "9")) return;
  }
  const next = new Uint8Array(boardLength());
  for (let i = 0; i < text.length; i++) {
    if (!seedIsActive(i)) continue;
    const ch = text[i];
    if (ch >= "1" && ch <= "9") next[i] = ch.charCodeAt(0) - 48;
  }
  seedCells = next;
  renderSeed();
}

function moveSeed(deltaRow, deltaCol) {
  if (isEdges()) {
    const four = edgesFourSided(variant);
    if (seedSelected < 81) {
      const row = (seedSelected / 9) | 0;
      const col = seedSelected % 9;
      const nextRow = row + deltaRow;
      const nextCol = col + deltaCol;
      if (deltaRow < 0 && row === 0) seedSelected = 81 + 9 + col;
      else if (deltaCol < 0 && col === 0) seedSelected = 81 + row;
      else if (four && deltaCol > 0 && col === 8) seedSelected = 81 + 18 + row;
      else if (four && deltaRow > 0 && row === 8) seedSelected = 81 + 27 + col;
      else if (nextRow >= 0 && nextRow < 9 && nextCol >= 0 && nextCol < 9) seedSelected = nextRow * 9 + nextCol;
    } else if (seedSelected < 90) {
      const row = seedSelected - 81;
      if (deltaCol > 0) seedSelected = row * 9;
      else if (deltaRow && row + deltaRow >= 0 && row + deltaRow < 9) seedSelected = 81 + row + deltaRow;
    } else if (seedSelected < 99) {
      const col = seedSelected - 90;
      if (deltaRow > 0) seedSelected = col;
      else if (deltaCol && col + deltaCol >= 0 && col + deltaCol < 9) seedSelected = 90 + col + deltaCol;
    } else if (seedSelected < 108) {
      const row = seedSelected - 99;
      if (deltaCol < 0) seedSelected = row * 9 + 8;
      else if (deltaRow && row + deltaRow >= 0 && row + deltaRow < 9) seedSelected = 99 + row + deltaRow;
    } else {
      const col = seedSelected - 108;
      if (deltaRow < 0) seedSelected = 72 + col;
      else if (deltaCol && col + deltaCol >= 0 && col + deltaCol < 9) seedSelected = 108 + col + deltaCol;
    }
    renderSeed();
    return;
  }
  if (isEitherOr()) {
    if (seedSelected < 72) {
      const row = (seedSelected / 8) | 0;
      const col = seedSelected % 8;
      const nextRow = row + deltaRow;
      const nextCol = col + deltaCol;
      if (deltaCol && nextCol >= 0 && nextCol < 8) seedSelected = row * 8 + nextCol;
      else if (deltaRow && nextRow >= 0 && nextRow < 9) seedSelected = nextRow * 8 + col;
      else if (deltaCol > 0 && col === 7) seedSelected = 72 + 7 * 8 + Math.min(row, 7);
      else if (deltaRow > 0 && row === 8) seedSelected = 72 + col * 8 + 7;
    } else {
      const rest = seedSelected - 72;
      const col = (rest / 8) | 0;
      const row = rest % 8;
      const nextRow = row + deltaRow;
      const nextCol = col + deltaCol;
      if (deltaRow && nextRow >= 0 && nextRow < 8) seedSelected = 72 + col * 8 + nextRow;
      else if (deltaCol && nextCol >= 0 && nextCol < 9) seedSelected = 72 + nextCol * 8 + row;
      else if (deltaRow < 0 && row === 0) seedSelected = Math.min(col, 7);
      else if (deltaCol < 0 && col === 0) seedSelected = row * 8;
    }
    renderSeed();
    return;
  }
  const cols = seedColumns();
  const rows = seedCells.length / cols;
  let row = (seedSelected / cols) | 0;
  let col = seedSelected % cols;
  for (let step = 0; step < rows + cols; step++) {
    row += deltaRow;
    col += deltaCol;
    if (row < 0 || col < 0 || row >= rows || col >= cols) return;
    const index = row * cols + col;
    if (seedIsActive(index)) {
      seedSelected = index;
      renderSeed();
      return;
    }
  }
}

function stepSeed(direction) {
  let index = seedSelected + direction;
  const limit = isEdges() ? 117 : seedCells.length;
  while (index >= 0 && index < limit) {
    if (seedIsActive(index)) {
      seedSelected = index;
      renderSeed();
      return true;
    }
    index += direction;
  }
  return false;
}

function editSeedCell(digit) {
  if (searching || !seedIsActive(seedSelected)) return;
  seedAwaitingOnes = false;
  if (isEdges()) {
    if (seedSelected < 81) seedEdges.grid[seedSelected] = digit > 0 && digit < 10 ? digit : 0;
    else seedEdges.clues[seedSelected - 81] = digit;
    panel.seedError.textContent = "";
    panel.seedNote.textContent = "";
    writeSeedText();
    renderSeed();
    return;
  }
  seedCells[seedSelected] = digit;
  panel.seedError.textContent = "";
  panel.seedNote.textContent = "";
  writeSeedText();
  renderSeed();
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
  if (!hasBest()) return;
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
    if (hasBest() && job.clues > best) continue;
    if (!chosen || job.clues < chosen.clues || (job.clues === chosen.clues && job.id < chosen.id)) {
      chosen = job;
    }
  }
  return chosen;
}

function pumpRating() {
  ensureRatingWorkers();
  ratingInFlight = ratingWorkers.filter((worker) => worker.jobId).length;
  ratingQueue = ratingQueue.filter((job) => job.gen === searchGen && (job.inFlight || !hasBest() || job.clues <= best));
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
    puzzle = parseBoard(job.puzzle);
  } catch {
    return;
  }
  const current = hasBest() ? { clues: best, score: bestScore } : null;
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
  const clues = countBoardClues(puzzle);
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
    (isClassic16() || job.solution.length === solutionLength()) &&
    solutionString(check.solution) !== job.solution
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
    hasBest()
      ? ` Best so far: ${best} clues, ${formatRating(steps[steps.length - 1].rating, bestScore)}.`
      : "";
  finishSearch(`Search stopped.${kept}`);
}

function updateProgress() {
  const elapsed = formatElapsed(Date.now() - started);
  const bestText =
    hasBest() ? `${best} clues, ${formatRating(steps[steps.length - 1].rating, bestScore)}` : "starting";
  panel.progressText.textContent = `Searching… ${elapsed} · best so far ${bestText}`;
}

function acceptPuzzle(msg) {
  if (settled || pendingStop) return;
  if (typeof msg.puzzle !== "string") return;
  if (!isClassic16() && !isIntersection() && !isPencilmark() && !isEdges() && msg.puzzle.length !== boardLength()) return;
  let puzzle;
  try {
    puzzle = parseBoard(msg.puzzle);
  } catch {
    return;
  }
  const clues = countBoardClues(puzzle);
  if (clues !== msg.clues || clues > best) return;
  if (typeof msg.solution !== "string") return;
  if (!isClassic16() && msg.solution.length !== solutionLength()) return;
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
  panel.seedError.textContent = "";
  panel.seedNote.textContent = "";
  let starting = null;
  if (panel.seedInput.value.trim()) {
    try {
      starting = analyzeStartingGrid(variant, panel.seedInput.value);
    } catch (err) {
      panel.seedError.textContent = err && err.message ? err.message : "Starting grid could not be used.";
      return;
    }
    if (starting && starting.note) panel.seedNote.textContent = starting.note;
  }
  searchGen += 1;
  settled = false;
  pendingStop = "";
  best = clueCap();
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
      worker.postMessage({
        type: "start",
        variant: canonicalVariant(variant),
        seed,
        stream: i + 1,
        seedSolution: starting ? Array.from(starting.solution) : null,
        seedPuzzle: starting && starting.uniquePuzzle
          ? isEdges()
            ? { grid: Array.from(starting.uniquePuzzle.grid), clues: Array.from(starting.uniquePuzzle.clues) }
            : Array.from(starting.uniquePuzzle)
          : null,
      });
    }
    if (starting && starting.kind === "unique") {
      acceptPuzzle({
        clues: countBoardClues(starting.puzzle),
        puzzle: boardString(starting.puzzle),
        solution: solutionString(starting.solution),
      });
      panel.seedNote.textContent = "Starting from this unique puzzle and its completed solution.";
    } else if (starting && starting.kind === "complete") {
      panel.seedNote.textContent = "Seeding the search from this completed grid.";
    }
  } catch (err) {
    fail(err && err.message ? err.message : "Could not start the search.");
  }
}

function showVariant(next) {
  if (searching || pendingStop) {
    variantSelect.value = variant;
    return;
  }
  searchGen += 1;
  ratingQueue = [];
  variant = canonicalVariant(next);
  if (!copy[variant]) variant = "classic";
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
  const slide = isSlide();
  const rect = isRect();
  const wide = isClassic16();
  const eitherOr = isEitherOr();
  const extended = isExtended();
  const disjoint = isDisjointGrids();
  const intersection = isIntersection();
  const pencilmark = isPencilmark();
  const edges = isEdges();
  const wideText = slide || eitherOr || extended;
  panel.stringLabel.textContent = wide
    ? "256-token grid"
    : disjoint
      ? "162-character string"
      : intersection
        ? "81 comma-separated clues"
      : pencilmark
        ? `${pencilmarkTitle(variant)} string`
      : edges
        ? `${edgesTitle(variant)} string`
      : wideText
        ? "144-character string"
        : rect
          ? "108-character string"
          : "81-character string";
  panel.copyText.textContent = wide
    ? "Copy 256-token grid"
    : disjoint
      ? "Copy 162-char string"
      : intersection
        ? "Copy clue string"
      : pencilmark
        ? `Copy ${pencilmarkTitle(variant)} string`
      : edges
        ? `Copy ${edgesTitle(variant)} string`
      : wideText
        ? "Copy 144-char string"
        : rect
          ? "Copy 108-char string"
          : "Copy 81-char string";
  panel.copyText.dataset.label = panel.copyText.textContent;
  panel.puzzleCaption.textContent = wide
    ? "Classic 16×16 puzzle"
    : eitherOr
      ? "Either Or puzzle"
      : extended
        ? "Extended puzzle"
        : disjoint
          ? "Puzzle Grid A & Puzzle Grid B"
          : slide
            ? "Gattai slide puzzle"
            : rect
              ? "Gattai rectangle puzzle"
              : edges
                ? `${edgesTitle(variant)} puzzle`
                : "Puzzle";
  panel.solutionCaption.textContent = wide
    ? "Classic 16×16 solution"
    : eitherOr
      ? "Either Or solution"
      : extended
        ? "Extended solution"
        : disjoint
          ? "Solution Grid A & Solution Grid B"
          : slide
            ? "Gattai slide solution"
            : rect
              ? "Gattai rectangle solution"
              : edges
                ? `${edgesTitle(variant)} solution`
                : "Solution";
  panel.puzzleGridB.hidden = !disjoint;
  panel.solutionGridB.hidden = !disjoint;
  panel.puzzleACaption.hidden = !disjoint;
  panel.puzzleBCaption.hidden = !disjoint;
  panel.solutionACaption.hidden = !disjoint;
  panel.solutionBCaption.hidden = !disjoint;
  panel.puzzleGrid.classList.toggle("gattai", slide || rect);
  panel.solutionGrid.classList.toggle("gattai", slide || rect);
  panel.puzzleGrid.classList.toggle("rectangle", rect);
  panel.solutionGrid.classList.toggle("rectangle", rect);
  panel.puzzleGrid.classList.toggle("classic16", wide);
  panel.solutionGrid.classList.toggle("classic16", wide);
  panel.puzzleGrid.classList.toggle("either-or", eitherOr);
  panel.solutionGrid.classList.toggle("either-or", eitherOr);
  panel.puzzleGrid.classList.toggle("extended", extended);
  panel.solutionGrid.classList.toggle("extended", extended);
  panel.puzzleGrid.classList.toggle("intersection", intersection || pencilmark);
  panel.solutionGrid.classList.toggle("intersection", intersection || pencilmark);
  panel.puzzleGrid.classList.toggle("pencilmark", pencilmark);
  panel.solutionGrid.classList.toggle("pencilmark", pencilmark);
  panel.puzzleGrid.classList.toggle("edges", edges);
  panel.solutionGrid.classList.toggle("edges", edges);
  panel.puzzleString.classList.toggle("token-grid", wide);
  updateSeedPlaceholder();
  panel.seedError.textContent = "";
  panel.seedNote.textContent = "";
  resetSeedBoard();
  variantSelect.value = variant;
}

panel.start.addEventListener("click", startSearch);
panel.seedClear.addEventListener("click", () => {
  if (searching) return;
  clearSeed();
  panel.seedGrid.focus();
});
  panel.seedInput.addEventListener("input", () => {
  if (seedSyncing || searching) return;
  applySeedText(panel.seedInput.value);
});
panel.seedInput.addEventListener("change", () => {
  if (seedSyncing || searching) return;
  if (isPencilmark() && pencilmarkSolutionGrid(panel.seedInput.value)) {
    seedCells = new Uint16Array(81);
    renderSeed();
    return;
  }
  if (isEdges() && edgesSolutionGrid(panel.seedInput.value)) {
    seedEdges = emptyEdgesSeed();
    renderSeed();
  }
});
panel.seedGrid.addEventListener("click", (event) => {
  if (searching) return;
  const target = isEitherOr()
    ? event.target.closest(".border-clue")
    : isEdges()
      ? event.target.closest(".cell, .edges-clue")
      : event.target.closest(".cell");
  if (!target || !panel.seedGrid.contains(target)) return;
  const index = Number(target.dataset.index);
  if (!seedIsActive(index)) return;
  seedSelected = index;
  seedAwaitingOnes = false;
  renderSeed();
  panel.seedGrid.focus();
});
panel.seedGrid.addEventListener("keydown", (event) => {
  if (searching) return;
  if (isClassic16() && seedAwaitingOnes && event.key >= "0" && event.key <= "6" && seedCells[seedSelected] === 1) {
    event.preventDefault();
    editSeedCell(10 + (event.key.charCodeAt(0) - 48));
    return;
  }
  if (isPencilmark() && event.key >= "1" && event.key <= "9") {
    event.preventDefault();
    const digit = event.key.charCodeAt(0) - 48;
    const bit = 1 << (digit - 1);
    const current = seedCells[seedSelected] || 0;
    if (current & bit) editSeedCell(current & ~bit);
    else {
      let count = 0;
      let bits = current;
      while (bits) {
        count++;
        bits &= bits - 1;
      }
      if (count < pencilmarkSize(variant)) editSeedCell(current | bit);
    }
    return;
  }
  if (isEdges() && seedSelected >= 81 && event.key >= "0" && event.key <= "9") {
    event.preventDefault();
    const current = seedEdges.clues[seedSelected - 81];
    const typed = event.key.charCodeAt(0) - 48;
    const next = current < 0 ? typed : Number(String(current) + event.key);
    if (next > edgesClueMax(variant)) return;
    if (next < edgesClueMin(variant) && next !== 0) return;
    if (next === 0 && edgesClueMin(variant) > 0) {
      editSeedCell(-1);
      return;
    }
    editSeedCell(next);
    return;
  }
  if (isEdges() && seedSelected >= 81 && event.key === "Backspace") {
    event.preventDefault();
    const current = seedEdges.clues[seedSelected - 81];
    if (current < 0) return;
    const text = String(current);
    editSeedCell(text.length > 1 ? Number(text.slice(0, -1)) : -1);
    return;
  }
  if (isEdges() && (event.key === "Delete" || event.key === "." || (seedSelected >= 81 && event.key === "0" && edgesClueMin(variant) > 0))) {
    event.preventDefault();
    editSeedCell(seedSelected >= 81 ? -1 : 0);
    return;
  }
  if (isIntersection() && event.key >= "0" && event.key <= "9") {
    event.preventDefault();
    if (event.key === "0" && !seedCells[seedSelected]) {
      editSeedCell(0);
      return;
    }
    const next = Number(String(seedCells[seedSelected] || "") + event.key);
    if (next > 9999) return;
    editSeedCell(next);
    return;
  }
  if (isIntersection() && event.key === "Backspace") {
    event.preventDefault();
    const text = String(seedCells[seedSelected] || "");
    editSeedCell(text.length > 1 ? Number(text.slice(0, -1)) : 0);
    return;
  }
  if (event.key >= "1" && event.key <= "9") {
    event.preventDefault();
    const digit = event.key.charCodeAt(0) - 48;
    editSeedCell(digit);
    seedAwaitingOnes = isClassic16() && digit === 1;
    return;
  }
  if (event.key === "Backspace" || event.key === "Delete" || event.key === "." || (!isClassic16() && event.key === "0")) {
    event.preventDefault();
    editSeedCell(0);
    return;
  }
  seedAwaitingOnes = false;
  if (event.key === "ArrowLeft") {
    event.preventDefault();
    moveSeed(0, -1);
  } else if (event.key === "ArrowRight") {
    event.preventDefault();
    moveSeed(0, 1);
  } else if (event.key === "ArrowUp") {
    event.preventDefault();
    moveSeed(-1, 0);
  } else if (event.key === "ArrowDown") {
    event.preventDefault();
    moveSeed(1, 0);
  } else if (event.key === "Tab") {
    if (stepSeed(event.shiftKey ? -1 : 1)) event.preventDefault();
  }
});
panel.stop.addEventListener("click", () => {
  if (!searching || settled || pendingStop) return;
  stopWorkers();
  pendingStop = "Search stopped.";
  panel.seedInput.disabled = false;
  panel.seedClear.disabled = false;
  panel.seedGrid.setAttribute("aria-disabled", "false");
  panel.seedGrid.tabIndex = 0;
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
    const result = await copyGridImage(
      panel.puzzle,
      isSlide() || isRect() || isClassic16() || isEitherOr() || isExtended() || isDisjointGrids() || isIntersection() || isPencilmark() || isEdges() ? panel.solution : null,
      markDiagonals(),
      isClassic16()
        ? "classic-16.png"
        : isEitherOr()
          ? "either-or.png"
          : isExtended()
            ? "extended.png"
            : isDisjointGrids()
              ? "disjoint-grids.png"
              : isIntersection()
                ? `${variant}.png`
              : isPencilmark()
                ? `${variant}.png`
              : isEdges()
                ? `${variant}.png`
              : isSlide()
                ? "gattai-slide.png"
                : isRect()
                  ? "gattai-rectangle.png"
                  : `${variant}-puzzle.png`,
      isClassic16()
        ? "classic16"
        : isEitherOr()
          ? "either-or"
          : isExtended()
            ? "extended"
            : isDisjointGrids()
              ? "disjoint-grids"
              : isIntersection()
                ? variant
              : isPencilmark()
                ? variant
              : isEdges()
                ? variant
              : isSlide()
                ? "slide"
                : isRect()
                  ? "rectangle"
                  : ""
    );
    if (result.copied) flashButton(panel.copyImage, "Copied");
    else {
      panel.status.textContent =
        "This browser cannot put images on the clipboard, so the puzzle image was downloaded.";
    }
  } catch {
    panel.status.textContent = "Could not copy the puzzle image.";
  }
});

variantSelect.addEventListener("change", () => {
  showVariant(variantSelect.value);
});

aboutButton.addEventListener("click", () => {
  openAbout();
});

aboutClose.addEventListener("click", () => {
  closeAbout();
});

aboutDialog.addEventListener("click", (event) => {
  if (event.target === aboutDialog) closeAbout();
});

aboutDialog.addEventListener("cancel", (event) => {
  event.preventDefault();
  closeAbout();
});

rulesToggle.addEventListener("click", () => {
  const open = panel.rules.hidden;
  setRulesOpen(open);
  writeRulesOpen(open);
});

panel.stop.disabled = true;
setRulesOpen(readRulesOpen());
showVariant("classic");
