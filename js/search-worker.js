import { puzzleToString, verifyUnique } from "./solver.js";
import { clueCount, verifyVariant } from "./variant.js";
import { gattaiClueCount, gattaiPuzzleToString, verifyGattai } from "./gattai.js";
import {
  gattaiRectClueCount,
  gattaiRectPuzzleToString,
  verifyGattaiRect,
} from "./gattai-rect.js";
import {
  classic16ClueCount,
  classic16PuzzleToString,
  verifyClassic16,
} from "./classic16.js";
import {
  eitherOrClueCount,
  eitherOrPuzzleToString,
  eitherOrSolutionToString,
  verifyEitherOr,
} from "./either-or.js";
import {
  extendedClueCount,
  extendedPuzzleToString,
  verifyExtended,
} from "./extended.js";
import {
  disjointGridsClueCount,
  disjointGridsPuzzleToString,
  verifyDisjointGrids,
} from "./disjoint-grids.js";
import {
  intersectionClueCount,
  intersectionMode,
  intersectionModeIndex,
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
  pencilmarkSize,
  pencilmarkSolutionToString,
  pencilmarkStringToPuzzle,
  verifyPencilmark,
} from "./pencilmark.js";
import { isEdgesVariant, runEdgesSearch } from "./edges.js";

let stop = false;
let improvedAt = Date.now();
let seenBest = 257;

function post(msg) {
  self.postMessage(msg);
}

function wasmFile(variant) {
  variant = canonicalVariant(variant);
  if (variant === "classic-16") return "search_classic16.wasm";
  if (variant === "either-or") return "search_either_or.wasm";
  if (variant === "extended") return "search_extended.wasm";
  if (variant === "disjoint-grids") return "search_disjoint_grids.wasm";
  if (isIntersectionVariant(variant)) return "search_intersection.wasm";
  if (isPencilmarkVariant(variant)) return "search_pencilmark.wasm";
  if (variant === "gattai") return "search_gattai.wasm";
  if (variant === "gattai-rectangle") return "search_gattai_rect.wasm";
  if (variant === "diagonal") return "search_diag.wasm";
  if (variant === "anti") return "search_anti.wasm";
  if (variant === "queen") return "search_queen.wasm";
  if (variant === "dutch") return "search_dutch.wasm";
  if (variant === "pole") return "search_pole.wasm";
  if (variant === "sums") return "search_sums.wasm";
  if (variant === "touchy") return "search_touchy.wasm";
  if (variant === "quadro") return "search_quadro.wasm";
  if (variant === "one-of-each") return "search_one_of_each.wasm";
  if (variant === "double-diagonal") return "search_double_diagonal.wasm";
  if (variant === "hashtag") return "search_hashtag.wasm";
  if (variant === "anti-king") return "search_anti_king.wasm";
  if (variant === "anti-knight") return "search_anti_knight.wasm";
  if (variant === "anti-king-and-anti-knight") return "search_anti_king_knight.wasm";
  if (variant === "anti-knight-or-anti-king") return "search_anti_knight_or_king.wasm";
  if (variant === "entropy") return "search_entropy.wasm";
  if (variant === "anti-battenburg") return "search_anti_battenburg.wasm";
  if (variant === "windoku") return "search_windoku.wasm";
  if (variant === "anti-windoku") return "search_anti_windoku.wasm";
  if (variant === "non-consecutive") return "search_nonconsecutive.wasm";
  if (variant === "disjoint-groups") return "search_disjoint.wasm";
  return "search17.wasm";
}

function checkPuzzle(variant, puzzle) {
  variant = canonicalVariant(variant);
  if (variant === "classic-16") return verifyClassic16(puzzle);
  if (variant === "either-or") return verifyEitherOr(puzzle);
  if (variant === "extended") return verifyExtended(puzzle);
  if (variant === "disjoint-grids") return verifyDisjointGrids(puzzle);
  if (isIntersectionVariant(variant)) return verifyIntersection(puzzle, intersectionMode(variant));
  if (isPencilmarkVariant(variant)) return verifyPencilmark(puzzle, pencilmarkSize(variant));
  if (variant === "gattai") return verifyGattai(puzzle);
  if (variant === "gattai-rectangle") return verifyGattaiRect(puzzle);
  if (variant === "classic") {
    const result = verifyUnique(puzzle);
    result.ok = Boolean(result.complete && result.unique && result.solution);
    return result;
  }
  return verifyVariant(variant, puzzle);
}

async function loadWasm(variant, onBreakthrough) {
  const url = new URL(`../wasm/${wasmFile(variant)}`, import.meta.url);
  let instance;
  const imports = {
    env: {
      host_now_ms: () => Date.now(),
      host_should_stop: () => {
        if (stop) return 1;
        if (variant === "classic-16" && Date.now() - improvedAt >= 20 * 60 * 1000) return 1;
        return 0;
      },
      host_progress: () => {},
      host_breakthrough: (clues) => {
        if (clues < seenBest) {
          seenBest = clues;
          improvedAt = Date.now();
        }
        onBreakthrough(instance, clues);
      },
    },
  };
  try {
    const result = await WebAssembly.instantiateStreaming(fetch(url), imports);
    instance = result.instance;
  } catch {
    const bytes = await fetch(url).then((response) => {
      if (!response.ok) throw new Error("Could not load the puzzle search");
      return response.arrayBuffer();
    });
    const result = await WebAssembly.instantiate(bytes, imports);
    instance = result.instance;
  }
  return instance;
}

function readGrid(instance, ptr, length) {
  const mem = new Uint8Array(instance.exports.memory.buffer);
  return mem.slice(ptr, ptr + length);
}

function writeSeed(instance, seedSolution, seedPuzzle) {
  if (!seedSolution) {
    if (instance.exports.set_seed_mode) instance.exports.set_seed_mode(0);
    return;
  }
  if (
    !instance.exports.seed_solution_ptr ||
    !instance.exports.seed_puzzle_ptr ||
    !instance.exports.set_seed_mode
  ) {
    throw new Error("This search cannot use a starting grid.");
  }
  const memory = new Uint8Array(instance.exports.memory.buffer);
  memory.set(seedSolution, instance.exports.seed_solution_ptr());
  if (seedPuzzle) {
    if (instance.exports.set_clue_mode || instance.exports.set_mark_size) {
      const wide = new Uint16Array(instance.exports.memory.buffer);
      wide.set(seedPuzzle, instance.exports.seed_puzzle_ptr() / 2);
    } else {
      memory.set(seedPuzzle, instance.exports.seed_puzzle_ptr());
    }
    instance.exports.set_seed_mode(2);
  } else {
    instance.exports.set_seed_mode(1);
  }
}

async function search(variant, seed, tid, seedSolution, seedPuzzle) {
  stop = false;
  improvedAt = Date.now();
  seenBest = 257;
  if (isEdgesVariant(variant)) {
    let best = 81 + 36;
    const mixed = (BigInt(seed) + BigInt(tid || 1) * 0x9e3779b97f4a7c15n).toString();
    await runEdgesSearch({
      variant,
      seed: mixed,
      shouldStop: () => stop,
      seedSolution,
      seedPuzzle,
      onPuzzle: (found) => {
        if (stop || found.clues > best) return;
        best = found.clues;
        post({
          type: "puzzle",
          clues: found.clues,
          puzzle: found.puzzle,
          solution: found.solution,
        });
      },
    });
    post({ type: "stopped", best });
    return;
  }
  let instance;
  const gattai = variant === "gattai";
  const rectangle = variant === "gattai-rectangle";
  const classic16 = variant === "classic-16";
  const eitherOr = variant === "either-or";
  const extended = variant === "extended";
  const disjoint = variant === "disjoint-grids";
  variant = canonicalVariant(variant);
  const intersection = isIntersectionVariant(variant);
  const pencilmark = isPencilmarkVariant(variant);
  const wide = intersection || pencilmark;
  const length = classic16 ? 256 : disjoint ? 162 : gattai || eitherOr || extended ? 144 : rectangle ? 108 : 81;
  let best = classic16 ? 256 : disjoint ? 162 : eitherOr ? 144 : extended ? 108 : gattai ? 126 : rectangle ? 108 : 81;
  let lastText = "";
  instance = await loadWasm(variant, (inst, clues) => {
    if (stop) return;
    const puzzle = wide
      ? Array.from(new Uint16Array(inst.exports.memory.buffer, inst.exports.puzzle_ptr(), 81))
      : readGrid(inst, inst.exports.puzzle_ptr(), length);
    const parsed = intersection
      ? intersectionStringToPuzzle(intersectionPuzzleToString(puzzle), intersectionMode(variant))
      : pencilmark
        ? pencilmarkStringToPuzzle(pencilmarkPuzzleToString(puzzle), pencilmarkSize(variant))
        : puzzle;
    const text = intersection
      ? intersectionPuzzleToString(puzzle)
      : pencilmark
        ? pencilmarkPuzzleToString(puzzle)
      : classic16
      ? classic16PuzzleToString(puzzle)
      : eitherOr
        ? eitherOrPuzzleToString(puzzle)
        : extended
          ? extendedPuzzleToString(puzzle)
          : disjoint
            ? disjointGridsPuzzleToString(puzzle)
            : gattai
            ? gattaiPuzzleToString(puzzle)
            : rectangle
              ? gattaiRectPuzzleToString(puzzle)
              : puzzleToString(puzzle);
    if (clues > best) return;
    if (text === lastText) return;
    let check;
    try {
      check = checkPuzzle(variant, wide ? parsed : puzzle);
    } catch {
      return;
    }
    const counted = intersection
      ? intersectionClueCount(parsed)
      : pencilmark
        ? pencilmarkClueCount(parsed)
      : classic16
      ? classic16ClueCount(puzzle)
      : eitherOr
        ? eitherOrClueCount(puzzle)
        : extended
          ? extendedClueCount(puzzle)
          : disjoint
            ? disjointGridsClueCount(puzzle)
            : gattai
            ? gattaiClueCount(puzzle)
            : rectangle
              ? gattaiRectClueCount(puzzle)
              : clueCount(puzzle);
    if (!check.ok || counted !== clues || !check.solution) return;
    if (clues < best) best = clues;
    lastText = text;
    post({
      type: "puzzle",
      clues,
      puzzle: text,
      solution: intersection
        ? intersectionSolutionToString(check.solution)
        : pencilmark
          ? pencilmarkSolutionToString(check.solution)
        : classic16
        ? classic16PuzzleToString(check.solution)
        : eitherOr
          ? eitherOrSolutionToString(check.solution)
          : extended
            ? extendedPuzzleToString(check.solution)
            : disjoint
              ? disjointGridsPuzzleToString(check.solution)
              : gattai
              ? gattaiPuzzleToString(check.solution)
              : rectangle
                ? gattaiRectPuzzleToString(check.solution)
                : puzzleToString(check.solution),
    });
  });

  if (intersection && instance.exports.set_clue_mode) instance.exports.set_clue_mode(intersectionModeIndex(variant));
  if (pencilmark && instance.exports.set_mark_size) instance.exports.set_mark_size(pencilmarkSize(variant));
  writeSeed(instance, seedSolution, seedPuzzle);

  const value = BigInt(seed);
  let slice = 0;
  while (!stop) {
    const sliceSeed = value + BigInt(slice) * 0x9e3779b97f4a7c15n;
    instance.exports.run_search(
      Number(sliceSeed & 0xffffffffn),
      Number((sliceSeed >> 32n) & 0xffffffffn),
      tid
    );
    if (stop || !classic16) break;
    const clues = instance.exports.best_clues();
    // A lineage that has sat above 61 clues for about 20 minutes is restarted.
    // A 59-61 result is continued, because a fresh lineage is less useful there.
    if (Date.now() - improvedAt >= 20 * 60 * 1000 && clues > 61 && instance.exports.reset_search_state) {
      instance.exports.reset_search_state();
      seenBest = 257;
    }
    improvedAt = Date.now();
    slice++;
  }
  post({ type: "stopped", best: instance.exports.best_clues() });
}

self.onmessage = (event) => {
  const msg = event.data || {};
  if (msg.type === "cancel") {
    stop = true;
    return;
  }
  if (msg.type === "start") {
    search(msg.variant, msg.seed, msg.stream, msg.seedSolution, msg.seedPuzzle).catch((err) => {
      post({ type: "error", message: err && err.message ? err.message : String(err) });
    });
  }
};
