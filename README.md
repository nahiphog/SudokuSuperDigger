# Seventeen

A small website that generates classic 9×9 Sudoku puzzles with exactly 17 clues and exactly one solution.

Seventeen is the minimum number of clues a classic Sudoku can have and still have a unique solution. This site does not store or download the known catalogue of 17-clue puzzles. Every puzzle is searched for from scratch in the browser.

## Use

Open the site and press **Generate 17-clue puzzle**. The search runs in background workers, and the page shows progress while it looks. When a puzzle is found, the page checks it again before drawing it:

- exactly 17 givens
- exactly one solution

The puzzle is shown as a 9×9 grid and as an 81-character string, with `.` for empty cells. **Show solution** fills the empty cells. **Add button** places another generator on the page. Those extra buttons are remembered in this browser.

On this machine, six generations with four workers took 31, 33, 33, 72, 74, and 117 seconds. The search is random, so two presses produce different puzzles, and a press can take longer than that range.

## How generation works

The browser runs the earlier C search compiled to WebAssembly, with one worker per processor core. The method is:

1. Fill a random complete grid.
2. Dig clues in random order, keeping a removal only when the puzzle still has one solution. The result is a minimal puzzle, usually with more than 17 clues.
3. Make exact sideways moves. Remove one clue and enumerate every solution of what remains. If some empty cell and digit appears in exactly one of those solutions, putting that digit back gives a different unique puzzle with the same number of clues.
4. Make exact reductions. Remove two clues and enumerate every solution. If some cell and digit appears in exactly one solution, adding it lowers the clue count by one.
5. When the search stalls, remove a few clues, take an alternative solution of the loosened puzzle, rebuild a unique puzzle around that solution, and dig again.

Solution enumeration can stop early if it hits a solution cap or a node budget. An early stop is treated as incomplete. Counts from an incomplete enumeration are never used to claim that a cell and digit are unique.

Before a puzzle is shown, the page runs a separate solve that counts solutions up to two, with no node budget. The puzzle is displayed only if that count is exactly one and the clue count is exactly 17.

## Run locally

```bash
python3 -m http.server 4173 --bind 127.0.0.1
```

Then open `http://127.0.0.1:4173`.

## Tests

```bash
node test/oracle.mjs
node test/search-parallel.mjs 4 180000
```

`test/oracle.mjs` checks the JavaScript verifier against a slower reference counter and checks that a node-budget cutoff is reported as incomplete. The page uses that verifier on every generated puzzle. `node test/wasm-generate.mjs` runs the WebAssembly search and accepts a result only after the same 17-clue uniqueness check.

To rebuild the WebAssembly module:

```bash
clang --target=wasm32 -O3 -nostdlib -fno-builtin \
  -Wl,--no-entry -Wl,--export=run_search -Wl,--export=puzzle_ptr \
  -Wl,--export=solution_ptr -Wl,--export=best_clues \
  -Wl,--initial-memory=67108864 -Wl,--max-memory=134217728 \
  -Wl,-z,stack-size=1048576 \
  -o wasm/search17.wasm wasm/search17.c
```
