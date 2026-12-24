import { Worker } from "node:worker_threads";
import { stringToPuzzle, verifySeventeen } from "../js/solver.js";

const threads = Number(process.argv[2] || 4);
const maxMs = Number(process.argv[3] || 180000);
const seedBase = BigInt(process.argv[4] || Date.now());
const t0 = Date.now();
const workers = [];
let done = false;

function stopAll() {
  for (const worker of workers) worker.terminate();
}

const found = await new Promise((resolve, reject) => {
  for (let i = 0; i < threads; i++) {
    const worker = new Worker(new URL("../js/wasm-node-worker.js", import.meta.url), {
      workerData: { seed: String(seedBase + BigInt(i)), tid: i, maxMs },
    });
    workers.push(worker);
    worker.on("message", (msg) => {
      if (msg.type === "found" && !done) {
        done = true;
        stopAll();
        resolve(msg);
      }
      if (msg.type === "error") {
        done = true;
        stopAll();
        reject(new Error(msg.message));
      }
    });
    worker.on("error", reject);
  }
  setTimeout(() => {
    if (!done) {
      done = true;
      stopAll();
      resolve(null);
    }
  }, maxMs + 3000);
});

if (!found) {
  console.log("NOT FOUND", Date.now() - t0);
  process.exit(1);
}
const check = verifySeventeen(stringToPuzzle(found.puzzleString));
console.log("FOUND", found.puzzleString);
console.log("verify", check.clues, check.solutions, check.ok, "wall_ms", Date.now() - t0);
if (!check.ok || check.clues !== 17 || check.solutions !== 1) process.exit(1);
process.exit(0);
