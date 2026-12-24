import { puzzleToString, verifySeventeen } from "./solver.js";

let stop = false;

function post(msg) {
  self.postMessage(msg);
}

async function loadWasm() {
  const url = new URL("../wasm/search17.wasm", import.meta.url);
  const imports = {
    env: {
      host_now_ms: () => Date.now(),
      host_should_stop: () => (stop ? 1 : 0),
      host_progress: (best, checked18, checked19) => {
        post({ type: "progress", best, checked18, checked19 });
      },
    },
  };
  try {
    const result = await WebAssembly.instantiateStreaming(fetch(url), imports);
    return result.instance;
  } catch {
    const bytes = await fetch(url).then((response) => {
      if (!response.ok) throw new Error("Could not load the puzzle search");
      return response.arrayBuffer();
    });
    const result = await WebAssembly.instantiate(bytes, imports);
    return result.instance;
  }
}

function readGrid(instance, ptr) {
  const mem = new Uint8Array(instance.exports.memory.buffer);
  return mem.slice(ptr, ptr + 81);
}

async function search(seed, tid) {
  stop = false;
  const instance = await loadWasm();
  const value = BigInt(seed);
  const found = instance.exports.run_search(
    Number(value & 0xffffffffn),
    Number((value >> 32n) & 0xffffffffn),
    tid
  );
  if (stop) {
    post({ type: "cancelled" });
    return;
  }
  if (!found) {
    post({ type: "miss" });
    return;
  }
  const puzzle = readGrid(instance, instance.exports.puzzle_ptr());
  const check = verifySeventeen(puzzle);
  if (!check.ok) {
    post({ type: "error", message: "Generated puzzle failed the 17-clue uniqueness check" });
    return;
  }
  post({
    type: "found",
    puzzle: puzzleToString(puzzle),
    solution: puzzleToString(check.solution),
  });
}

self.onmessage = (event) => {
  const msg = event.data || {};
  if (msg.type === "cancel") {
    stop = true;
    return;
  }
  if (msg.type === "start") {
    search(msg.seed, msg.stream).catch((err) => {
      post({ type: "error", message: err && err.message ? err.message : String(err) });
    });
  }
};
