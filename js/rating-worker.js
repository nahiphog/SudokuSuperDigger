/* Rating worker. Loads the diagonalize-my-sudoku engine and rates one puzzle at a time. */
importScripts("./rating/simulation-worker.js");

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
    const puzzle = gridFromString(msg.puzzle);
    const solution = gridFromString(msg.solution);
    const rated = Vt(puzzle, solution, Gt(msg.mode), {});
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
