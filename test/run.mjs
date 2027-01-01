import { spawnSync } from "node:child_process";
import { fileURLToPath } from "node:url";
import path from "node:path";

const root = path.dirname(fileURLToPath(import.meta.url));

function run(file, args = []) {
  const result = spawnSync(process.execPath, [path.join(root, file), ...args], {
    stdio: "inherit",
  });
  if (result.status !== 0) process.exit(result.status || 1);
}

run("variant-menu.mjs");
run("kakuro.mjs");
run("oracle.mjs");
run("variant-oracle.mjs");
run("rating.mjs");
run("gattai.mjs");
run("seed.mjs");
run("classic16.mjs");
run("disjoint-grids.mjs");
run("intersection.mjs");
run("pencilmark.mjs");
run("edges.mjs");
run("wasm-generate.mjs", ["4", "180000", "1357911"]);
