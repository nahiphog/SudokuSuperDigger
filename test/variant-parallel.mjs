import { Worker } from "node:worker_threads";
import { clueCount, stringToPuzzle, verifyVariant } from "../js/variant.js";

const variant = process.argv[2] || "diagonal";
const workersN = Number(process.argv[3] || 4);
const ms = Number(process.argv[4] || 120000);
const seed = process.argv[5] || String(Date.now());
const t0 = Date.now();
const chain = [];
let best = 81;
let left = workersN;

function accept(msg) {
  if (msg.clues >= best) return;
  const puzzle = stringToPuzzle(msg.puzzle);
  const check = verifyVariant(variant, puzzle);
  if (!check.ok || clueCount(puzzle) !== msg.clues) {
    console.error("rejected unverified puzzle", msg.puzzle);
    process.exitCode = 1;
    return;
  }
  best = msg.clues;
  const elapsedMs = Date.now() - t0;
  chain.push({ clues: best, elapsedMs, puzzle: msg.puzzle });
  console.log(`${variant} ${best} at ${(elapsedMs / 1000).toFixed(2)}s ${msg.puzzle}`);
}

await new Promise((resolve, reject) => {
  for (let i = 0; i < workersN; i++) {
    const worker = new Worker(new URL("./variant-node-worker.mjs", import.meta.url), {
      workerData: { variant, seed, tid: i + 1, maxMs: ms },
    });
    worker.on("message", (msg) => {
      if (msg.type === "breakthrough") accept(msg);
      if (msg.type === "error") reject(new Error(msg.message));
    });
    worker.on("error", reject);
    worker.on("exit", () => {
      left--;
      if (left === 0) resolve();
    });
  }
});

if (!chain.length) {
  console.error("no breakthrough");
  process.exit(1);
}
console.log("chain", chain.map((step) => step.clues).join("→"));
console.log("best", best, "seconds", ((Date.now() - t0) / 1000).toFixed(1));
if (process.exitCode) process.exit(process.exitCode);
