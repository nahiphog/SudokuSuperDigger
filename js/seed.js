import { isValidGrid, solveOne, stringToPuzzle, verifyUnique } from "./solver.js";
import { solutionFits, solveVariant, verifyVariant } from "./variant.js";
import {
  gattaiSolutionFits,
  gattaiStringToPuzzle,
  solveGattai,
  verifyGattai,
} from "./gattai.js";
import {
  gattaiRectSolutionFits,
  gattaiRectStringToPuzzle,
  solveGattaiRect,
  verifyGattaiRect,
} from "./gattai-rect.js";
import {
  classic16SolutionFits,
  classic16StringToPuzzle,
  solveClassic16,
  verifyClassic16,
} from "./classic16.js";
import {
  eitherOrSolutionFits,
  eitherOrStringToPuzzle,
  solveEitherOr,
  verifyEitherOr,
} from "./either-or.js";
import {
  extendedSolutionFits,
  extendedStringToPuzzle,
  isExtendedBlack,
  solveExtended,
  verifyExtended,
} from "./extended.js";
import {
  disjointGridsSolutionFits,
  disjointGridsStringToPuzzle,
  solveDisjointGrids,
  verifyDisjointGrids,
} from "./disjoint-grids.js";
import {
  intersectionMode,
  intersectionStringToPuzzle,
  isIntersectionVariant,
  solveIntersection,
  verifyIntersection,
} from "./intersection.js";
import {
  canonicalVariant,
  isPencilmarkVariant,
  pencilmarkMarksComplete,
  pencilmarkSize,
  pencilmarkSolutionFits,
  pencilmarkSolutionGrid,
  pencilmarkSeedFromString,
  solvePencilmark,
  verifyPencilmark,
} from "./pencilmark.js";
import {
  countEdges,
  edgesSolutionFits,
  edgesSolutionGrid,
  edgesStringToPuzzle,
  isEdgesVariant,
  solveEdges,
} from "./edges.js";

export function startingGridLength(variant) {
  if (variant === "classic-16") return 256;
  if (variant === "gattai" || variant === "either-or" || variant === "extended") return 144;
  if (variant === "gattai-rectangle") return 108;
  if (variant === "disjoint-grids") return 162;
  return 81;
}

export function normalizeStartingGrid(text) {
  return String(text || "").replace(/\s+/g, "");
}

function fail(message) {
  const error = new Error(message);
  error.seed = true;
  throw error;
}

function parseGrid(variant, text) {
  const length = startingGridLength(variant);
  if (text.length !== length) {
    fail(`Starting grid must be ${length} characters after removing spaces and line breaks.`);
  }
  for (const ch of text) {
    if (ch !== "." && ch !== "0" && (ch < "1" || ch > "9")) {
      fail("Starting grid may only contain digits 1–9, and . or 0 for empty cells.");
    }
  }
  try {
    if (variant === "gattai") return gattaiStringToPuzzle(text);
    if (variant === "gattai-rectangle") return gattaiRectStringToPuzzle(text);
    if (variant === "either-or") return eitherOrStringToPuzzle(text);
    if (variant === "extended") return extendedStringToPuzzle(text);
    if (variant === "disjoint-grids") return disjointGridsStringToPuzzle(text);
    return stringToPuzzle(text);
  } catch (err) {
    fail(err && err.message ? err.message : "Starting grid could not be read.");
  }
}

function isComplete(variant, puzzle) {
  if (variant === "gattai") {
    for (let i = 0; i < 144; i++) {
      const row = (i / 12) | 0;
      const col = i % 12;
      const active = (row < 9 && col < 9) || (row >= 3 && col >= 3);
      if (active && !puzzle[i]) return false;
    }
    return true;
  }
  if (variant === "extended") {
    for (let i = 0; i < 144; i++) if (!isExtendedBlack(i) && !puzzle[i]) return false;
    return true;
  }
  if (variant === "either-or") return false;
  if (variant === "disjoint-grids") {
    for (let i = 0; i < 162; i++) if (!puzzle[i]) return false;
    return true;
  }
  for (let i = 0; i < puzzle.length; i++) if (!puzzle[i]) return false;
  return true;
}

function emptyPuzzle(variant) {
  return new Uint8Array(startingGridLength(variant));
}

function completedFits(variant, grid) {
  const blank = emptyPuzzle(variant);
  if (variant === "classic") return isValidGrid(grid);
  if (variant === "gattai") return gattaiSolutionFits(blank, grid);
  if (variant === "gattai-rectangle") return gattaiRectSolutionFits(blank, grid);
  if (variant === "classic-16") return classic16SolutionFits(blank, grid);
  if (variant === "extended") return extendedSolutionFits(blank, grid);
  if (variant === "disjoint-grids") return disjointGridsSolutionFits(blank, grid);
  return solutionFits(variant, blank, grid);
}

function countAndSolve(variant, puzzle) {
  if (variant === "classic") {
    const checked = verifyUnique(puzzle);
    if (checked.solutions === 0) return { solutions: 0, solution: null };
    if (checked.solutions === 1) return { solutions: 1, solution: checked.solution };
    const solution = new Uint8Array(81);
    if (!solveOne(puzzle, solution)) return { solutions: 0, solution: null };
    return { solutions: checked.solutions, solution };
  }
  if (variant === "gattai") {
    const checked = verifyGattai(puzzle);
    if (checked.solutions === 0) return { solutions: 0, solution: null };
    if (checked.solutions === 1) return { solutions: 1, solution: checked.solution };
    return { solutions: checked.solutions, solution: solveGattai(puzzle) };
  }
  if (variant === "gattai-rectangle") {
    const checked = verifyGattaiRect(puzzle);
    if (checked.solutions === 0) return { solutions: 0, solution: null };
    if (checked.solutions === 1) return { solutions: 1, solution: checked.solution };
    return { solutions: checked.solutions, solution: solveGattaiRect(puzzle) };
  }
  if (variant === "classic-16") {
    const checked = verifyClassic16(puzzle);
    if (checked.solutions === 0) return { solutions: 0, solution: null };
    if (checked.solutions === 1) return { solutions: 1, solution: checked.solution };
    return { solutions: checked.solutions, solution: solveClassic16(puzzle) };
  }
  if (variant === "either-or") {
    const checked = verifyEitherOr(puzzle);
    if (checked.solutions === 0) return { solutions: 0, solution: null };
    if (checked.solutions === 1) return { solutions: 1, solution: checked.solution };
    return { solutions: checked.solutions, solution: solveEitherOr(puzzle) };
  }
  if (variant === "extended") {
    const checked = verifyExtended(puzzle);
    if (checked.solutions === 0) return { solutions: 0, solution: null };
    if (checked.solutions === 1) return { solutions: 1, solution: checked.solution };
    return { solutions: checked.solutions, solution: solveExtended(puzzle) };
  }
  if (variant === "disjoint-grids") {
    const checked = verifyDisjointGrids(puzzle);
    if (checked.solutions === 0) return { solutions: 0, solution: null };
    if (checked.solutions === 1) return { solutions: 1, solution: checked.solution };
    return { solutions: checked.solutions, solution: solveDisjointGrids(puzzle) };
  }
  if (isPencilmarkVariant(variant)) {
    const size = pencilmarkSize(variant);
    const checked = verifyPencilmark(puzzle, size);
    if (checked.solutions === 0) return { solutions: 0, solution: null };
    if (checked.solutions === 1) return { solutions: 1, solution: checked.solution };
    return { solutions: checked.solutions, solution: solvePencilmark(puzzle, size) };
  }
  if (isIntersectionVariant(variant)) {
    const mode = intersectionMode(variant);
    const checked = verifyIntersection(puzzle, mode);
    if (checked.solutions === 0) return { solutions: 0, solution: null };
    if (checked.solutions === 1) return { solutions: 1, solution: checked.solution };
    return { solutions: checked.solutions, solution: solveIntersection(puzzle, mode) };
  }
  const checked = verifyVariant(variant, puzzle);
  if (checked.solutions === 0) return { solutions: 0, solution: null };
  if (checked.solutions === 1) return { solutions: 1, solution: checked.solution };
  return { solutions: checked.solutions, solution: solveVariant(variant, puzzle) };
}

export function analyzeStartingGrid(variant, raw) {
  variant = canonicalVariant(variant);
  if (variant === "classic-16") {
    if (!String(raw || "").trim()) return null;
    let puzzle;
    try {
      puzzle = classic16StringToPuzzle(raw);
    } catch (err) {
      fail(err && err.message ? err.message : "Classic 16×16 starting grid could not be read.");
    }
    if (isComplete(variant, puzzle)) {
      if (!completedFits(variant, puzzle)) {
        fail("This completed grid violates the selected variant's constraints.");
      }
      return { kind: "complete", puzzle, solution: puzzle, uniquePuzzle: null, note: "" };
    }
    const solved = countAndSolve(variant, puzzle);
    if (!solved.solutions || !solved.solution) {
      fail("This grid has no valid completion under the selected variant.");
    }
    if (solved.solutions === 1) {
      return { kind: "unique", puzzle, solution: solved.solution, uniquePuzzle: puzzle, note: "" };
    }
    return {
      kind: "multiple",
      puzzle,
      solution: solved.solution,
      uniquePuzzle: null,
      note: "Multiple completions — seeding from one valid solution",
    };
  }
  if (isEdgesVariant(variant)) {
    const text = String(raw || "").trim();
    if (!text) return null;
    const completed = edgesSolutionGrid(text);
    if (completed) {
      if (!edgesSolutionFits({ grid: new Uint8Array(81), clues: new Int16Array(36).fill(-1) }, completed, variant)) {
        fail("This completed grid violates the selected variant's constraints.");
      }
      return { kind: "complete", puzzle: completed, solution: completed, uniquePuzzle: null, note: "" };
    }
    let puzzle;
    try {
      puzzle = edgesStringToPuzzle(text, variant);
    } catch (err) {
      fail(err && err.message ? err.message : "Edges starting grid could not be read.");
    }
    const found = countEdges(puzzle.grid, puzzle.clues, variant, 2);
    if (!found.solutions || !found.solution) {
      fail("This grid has no valid completion under the selected variant.");
    }
    if (found.solutions === 1) {
      return { kind: "unique", puzzle, solution: found.solution, uniquePuzzle: puzzle, note: "" };
    }
    return {
      kind: "multiple",
      puzzle,
      solution: found.solution || solveEdges(puzzle, variant),
      uniquePuzzle: null,
      note: "Multiple completions — seeding from one valid solution",
    };
  }
  if (isPencilmarkVariant(variant)) {
    const text = String(raw || "").trim();
    if (!text) return null;
    const size = pencilmarkSize(variant);
    const completed = pencilmarkSolutionGrid(text);
    if (completed) {
      if (!pencilmarkSolutionFits(new Uint16Array(81), completed, size)) {
        fail("This completed grid violates the selected variant's constraints.");
      }
      return { kind: "complete", puzzle: completed, solution: completed, uniquePuzzle: null, note: "" };
    }
    let puzzle;
    try {
      puzzle = pencilmarkSeedFromString(text, size);
    } catch (err) {
      fail(err && err.message ? err.message : "Pencilmark starting grid could not be read.");
    }
    if (!pencilmarkMarksComplete(puzzle, size)) {
      fail(`Each marked cell must hold exactly ${size} candidates.`);
    }
    const solved = countAndSolve(variant, puzzle);
    if (!solved.solutions || !solved.solution) {
      fail("This grid has no valid completion under the selected variant.");
    }
    if (solved.solutions === 1) {
      return { kind: "unique", puzzle, solution: solved.solution, uniquePuzzle: puzzle, note: "" };
    }
    return {
      kind: "multiple",
      puzzle,
      solution: solved.solution,
      uniquePuzzle: null,
      note: "Multiple completions — seeding from one valid solution",
    };
  }
  if (isIntersectionVariant(variant)) {
    const text = String(raw || "").trim();
    if (!text) return null;
    let puzzle;
    try {
      puzzle = intersectionStringToPuzzle(text, intersectionMode(variant));
    } catch (err) {
      fail(err && err.message ? err.message : "Intersection starting grid could not be read.");
    }
    const solved = countAndSolve(variant, puzzle);
    if (!solved.solutions || !solved.solution) {
      fail("This grid has no valid completion under the selected variant.");
    }
    if (solved.solutions === 1) {
      return { kind: "unique", puzzle, solution: solved.solution, uniquePuzzle: puzzle, note: "" };
    }
    return {
      kind: "multiple",
      puzzle,
      solution: solved.solution,
      uniquePuzzle: null,
      note: "Multiple completions — seeding from one valid solution",
    };
  }
  const text = normalizeStartingGrid(raw);
  if (!text) return null;
  if (variant === "either-or") {
    let puzzle;
    try {
      puzzle = eitherOrStringToPuzzle(text);
    } catch (err) {
      fail(err && err.message ? err.message : "Either Or starting grid could not be read.");
    }
    const solved = countAndSolve(variant, puzzle);
    if (!solved.solutions || !solved.solution) {
      fail("This grid has no valid completion under the selected variant.");
    }
    if (solved.solutions === 1) {
      return { kind: "unique", puzzle, solution: solved.solution, uniquePuzzle: puzzle, note: "" };
    }
    return {
      kind: "multiple",
      puzzle,
      solution: solved.solution,
      uniquePuzzle: null,
      note: "Multiple completions — seeding from one valid solution",
    };
  }
  const puzzle = parseGrid(variant, text);
  if (isComplete(variant, puzzle)) {
    if (!completedFits(variant, puzzle)) {
      fail("This completed grid violates the selected variant's constraints.");
    }
    return {
      kind: "complete",
      puzzle,
      solution: puzzle,
      uniquePuzzle: null,
      note: "",
    };
  }
  const solved = countAndSolve(variant, puzzle);
  if (!solved.solutions || !solved.solution) {
    fail("This grid has no valid completion under the selected variant.");
  }
  if (solved.solutions === 1) {
    return {
      kind: "unique",
      puzzle,
      solution: solved.solution,
      uniquePuzzle: puzzle,
      note: "",
    };
  }
  return {
    kind: "multiple",
    puzzle,
    solution: solved.solution,
    uniquePuzzle: null,
    note: "Multiple completions — seeding from one valid solution",
  };
}
