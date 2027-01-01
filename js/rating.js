// Variant names used by Sudoku Super digger, mapped to the rating engine modes.
export const RATING_MODE = {
  classic: "classic",
  diagonal: "diagonal",
  anti: "anti-diagonal",
  queen: "queen",
  dutch: "dutch-flatmates",
  pole: "pole-position",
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
  "disjoint-groups": "disjoint-groups",
  gattai: "gattai",
  "gattai-rectangle": "gattai-rectangle",
  "classic-16": "classic-16",
  "either-or": "either-or",
  extended: "extended",
  "disjoint-grids": "disjoint-grids",
  intersection_sum: "intersection_sum",
  intersection_product: "intersection_product",
  intersection_pencilmark: "intersection_pencilmark",
  pencilmark: "pencilmark-2",
  "pencilmark-2": "pencilmark-2",
  "pencilmark-3": "pencilmark-3",
  sandwich: "sandwich",
  "edge-difference": "edge-difference",
  skyscraper: "skyscraper",
  "x-sums": "x-sums",
  "sum-before-nine": "sum-before-nine",
};

export function ratingMode(variant) {
  const mode = RATING_MODE[variant];
  if (!mode) throw new Error("No rating mode for " + variant);
  return mode;
}

export function formatRating(rating, score) {
  return `${rating} (${score})`;
}

export function gridFromString(text) {
  if (typeof text !== "string" || text.length !== 81) throw new Error("grid must be 81 characters");
  return Array.from({ length: 9 }, (_, r) =>
    Array.from({ length: 9 }, (_, c) => {
      const ch = text[r * 9 + c];
      return ch === "." || ch === "0" ? 0 : Number(ch);
    })
  );
}

export function shouldDisplay(candidate, current) {
  if (!current) return true;
  if (candidate.clues < current.clues) return true;
  return candidate.clues === current.clues && candidate.score < current.score;
}
