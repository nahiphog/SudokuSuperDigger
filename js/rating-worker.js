/* Rating worker. Loads the diagonalize-my-sudoku engine and rates one puzzle at a time. */
importScripts(
  "./rating/simulation-worker.js",
  "./rating/gattai-remote-pairs.js",
  "./rating/gattai-phistomefel-ring.js",
  "./rating/gattai-rater.js",
  "./rating/classic16-rater.js",
  "./rating/either-or-rater.js",
  "./rating/extended-rater.js",
  "./rating/disjoint-grids-rater.js",
  "./rating/intersection-rater.js",
  "./rating/pencilmark-rater.js",
  "./rating/edges-rater.js"
);

function gridFromString(text) {
  return Array.from({ length: 9 }, (_, r) =>
    Array.from({ length: 9 }, (_, c) => {
      const ch = text[r * 9 + c];
      return ch === "." || ch === "0" ? 0 : Number(ch);
    })
  );
}

self.onmessage = (event) => {
  const msg = event.data || {};
  if (msg.type !== "rate") return;
  try {
    const rated =
      msg.mode === "classic-16"
        ? rateClassic16(msg.puzzle, msg.solution)
        : msg.mode === "either-or"
          ? rateEitherOr(msg.puzzle, msg.solution)
          : msg.mode === "extended"
            ? rateExtended(msg.puzzle, msg.solution)
            : msg.mode === "disjoint-grids"
              ? rateDisjointGrids(msg.puzzle, msg.solution)
              : msg.mode === "intersection_sum" || msg.mode === "intersection_product" || msg.mode === "intersection_pencilmark"
                ? rateIntersection(msg.puzzle, msg.solution, msg.mode === "intersection_sum" ? "sum" : msg.mode === "intersection_product" ? "product" : "pencilmark")
              : msg.mode === "pencilmark-2" || msg.mode === "pencilmark-3" || msg.mode === "pencilmark"
                ? ratePencilmark(msg.puzzle, msg.solution)
              : msg.mode === "sandwich" || msg.mode === "edge-difference" || msg.mode === "skyscraper" || msg.mode === "x-sums" || msg.mode === "sum-before-nine"
                ? rateEdges(msg.puzzle, msg.solution, msg.mode)
              : msg.mode === "gattai" || msg.mode === "gattai-rectangle"
              ? rateGattai(msg.puzzle, msg.solution, msg.mode === "gattai-rectangle" ? "rectangle" : "slide")
              : Qt(gridFromString(msg.puzzle), gridFromString(msg.solution), Ft(msg.mode), {});
    self.postMessage({
      type: "rated",
      id: msg.id,
      rating: rated.rating,
      score: rated.score,
    });
  } catch (err) {
    self.postMessage({
      type: "error",
      id: msg.id,
      message: err && err.message ? err.message : String(err),
    });
  }
};
