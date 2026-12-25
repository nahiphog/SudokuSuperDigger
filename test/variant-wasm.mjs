import fs from "node:fs";
import { clueCount, stringToPuzzle, verifyVariant } from "../js/variant.js";

const variant = process.argv[2] || "diagonal";
const ms = Number(process.argv[3] || 20000);
const file =
  variant === "diagonal"
    ? "search_diag.wasm"
    : variant === "queen"
      ? "search_queen.wasm"
      : variant === "dutch"
        ? "search_dutch.wasm"
        : variant === "pole"
          ? "search_pole.wasm"
          : variant === "sums"
            ? "search_sums.wasm"
            : variant === "touchy"
              ? "search_touchy.wasm"
              : variant === "quadro"
                ? "search_quadro.wasm"
                : "search_anti.wasm";
const bytes = fs.readFileSync(new URL(`../wasm/${file}`, import.meta.url));
const t0 = Date.now();
const chain = [];
let instance;

({ instance } = await WebAssembly.instantiate(bytes, {
  env: {
    host_now_ms: () => Date.now(),
    host_should_stop: () => (Date.now() - t0 >= ms ? 1 : 0),
    host_breakthrough: (clues) => {
      const mem = new Uint8Array(instance.exports.memory.buffer);
      const puzzle = mem.slice(instance.exports.puzzle_ptr(), instance.exports.puzzle_ptr() + 81);
      const text = [...puzzle].map((d) => (d ? String(d) : ".")).join("");
      const check = verifyVariant(variant, puzzle);
      if (!check.ok || clueCount(puzzle) !== clues) {
        throw new Error(`${variant} breakthrough failed uniqueness: ${text}`);
      }
      if (!chain.length || clues < chain[chain.length - 1].clues) {
        chain.push({ clues, elapsedMs: Date.now() - t0, puzzle: text });
      }
      console.log(`${variant} ${clues} at ${((Date.now() - t0) / 1000).toFixed(2)}s ${text}`);
    },
  },
}));

instance.exports.run_search(1, 0, 1);
if (!chain.length) {
  console.error("no verified breakthrough");
  process.exit(1);
}
for (let i = 1; i < chain.length; i++) {
  if (chain[i].clues >= chain[i - 1].clues) {
    console.error("breakthroughs must strictly decrease");
    process.exit(1);
  }
}
const best = chain[chain.length - 1];
const again = verifyVariant(variant, stringToPuzzle(best.puzzle));
if (!again.ok) {
  console.error("best puzzle failed the page check");
  process.exit(1);
}
console.log("best", best.clues, chain.map((step) => step.clues).join("→"));
