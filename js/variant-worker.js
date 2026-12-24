import { clueCount, puzzleToString, verifyVariant } from "./variant.js";

let stop = false;
let deadline = 0;

function post(msg) {
  self.postMessage(msg);
}

function shouldStop() {
  if (stop) return 1;
  if (deadline && Date.now() >= deadline) return 1;
  return 0;
}

async function loadWasm(variant, onBreakthrough) {
  const file = variant === "diagonal" ? "search_diag.wasm" : "search_anti.wasm";
  const url = new URL(`../wasm/${file}`, import.meta.url);
  let instance;
  const imports = {
    env: {
      host_now_ms: () => Date.now(),
      host_should_stop: () => shouldStop(),
      host_breakthrough: (clues) => {
        onBreakthrough(instance, clues);
      },
    },
  };
  try {
    const result = await WebAssembly.instantiateStreaming(fetch(url), imports);
    instance = result.instance;
  } catch {
    const bytes = await fetch(url).then((response) => {
      if (!response.ok) throw new Error("Could not load the variant search");
      return response.arrayBuffer();
    });
    const result = await WebAssembly.instantiate(bytes, imports);
    instance = result.instance;
  }
  return instance;
}

function readGrid(instance, ptr) {
  const mem = new Uint8Array(instance.exports.memory.buffer);
  return mem.slice(ptr, ptr + 81);
}

async function search(variant, seed, tid, limitMs) {
  stop = false;
  deadline = limitMs > 0 ? Date.now() + limitMs : 0;
  let instance;
  instance = await loadWasm(variant, (inst, clues) => {
    if (shouldStop()) return;
    const puzzle = readGrid(inst, inst.exports.puzzle_ptr());
    const solution = readGrid(inst, inst.exports.solution_ptr());
    // Worker-side check. The page repeats this before anything is shown.
    let check;
    try {
      check = verifyVariant(variant, puzzle);
    } catch {
      return;
    }
    if (!check.ok || clueCount(puzzle) !== clues) return;
    post({
      type: "breakthrough",
      clues,
      puzzle: puzzleToString(puzzle),
      solution: puzzleToString(check.solution || solution),
    });
  });

  const value = BigInt(seed);
  instance.exports.run_search(
    Number(value & 0xffffffffn),
    Number((value >> 32n) & 0xffffffffn),
    tid
  );
  post({ type: shouldStop() ? "stopped" : "done", best: instance.exports.best_clues() });
}

self.onmessage = (event) => {
  const msg = event.data || {};
  if (msg.type === "cancel") {
    stop = true;
    return;
  }
  if (msg.type === "start") {
    search(msg.variant, msg.seed, msg.stream, msg.limitMs || 0).catch((err) => {
      post({ type: "error", message: err && err.message ? err.message : String(err) });
    });
  }
};
