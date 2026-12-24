# Seventeen

A small website that searches for Sudoku puzzles from scratch in the browser.

- **Classic 17-clue**: a classic 9×9 puzzle with exactly 17 clues and one solution.
- **Diagonal**: normal Sudoku rules, and digits may not repeat on either main diagonal.
- **Anti-diagonal**: normal Sudoku rules, and each marked diagonal uses exactly three digits. Each of its three triplets is a permutation of those same three digits.

The site does not store or download a catalogue of known puzzles. Every puzzle is searched for in the browser.

## Use

Choose **Classic 17-clue**, **Diagonal**, or **Anti-diagonal**.

For the classic generator, press **Generate 17-clue puzzle**. The search runs in background workers. When a puzzle is found, the page checks it again before drawing it:

- exactly 17 givens
- exactly one solution

**Add button** places another generator on the page. Those extra buttons are remembered in this browser.

For Diagonal and Anti-diagonal, press **Start search**. The search keeps looking for a puzzle with fewer clues until you press **Stop**, or until an optional time limit in seconds runs out. Each time the search finds a puzzle with fewer clues than the best so far, the page records a breakthrough. The clue counts are shown as a chain, such as `17→16→13→12`, with the elapsed time of each step.

The page shows one board: the best puzzle found so far. It is drawn as a puzzle grid, with the completed solution beside it, and as an 81-character string with `.` for empty cells. In the solution grid, clue cells are black and cells filled in to complete the grid are blue. **Copy text** copies the 81-character string. **Copy image** copies the puzzle grid as a PNG. If the browser cannot put an image on the clipboard, the page downloads the image and says so.

A shown puzzle is displayed only after the page recounts its clues and confirms a single solution under the chosen rules.

On this machine, a browser diagonal search reached 13 clues in 77.0 seconds, with the chain `18→17→16→14→13`. A browser anti-diagonal search reached 11 clues in 4.04 seconds, with the chain `16→15→14→13→12→11`. A classic generation on the same page finished in 40.2 seconds. The searches are random, so another run can take a different path and a different amount of time.

## How generation works

The browser runs the earlier C searches compiled to WebAssembly, with one worker per processor core. The method is:

1. Fill a random complete grid that obeys the chosen rules.
2. Dig clues in random order, keeping a removal only when the puzzle still has one solution. The result is a minimal puzzle.
3. Make exact sideways moves. Remove one clue and enumerate every solution of what remains. If some empty cell and digit appears in exactly one of those solutions, putting that digit back gives a different unique puzzle with the same number of clues.
4. Make exact reductions. Remove two clues and enumerate every solution. If some cell and digit appears in exactly one solution, adding it lowers the clue count by one.
5. When the search stalls, remove a few clues, take an alternative solution of the loosened puzzle, rebuild a unique puzzle around that solution, and dig again.

Solution enumeration used during the search can stop early if it hits a solution cap or a node budget. An early stop is treated as incomplete. Counts from an incomplete enumeration are never used to claim that a cell and digit are unique.

Before a puzzle is shown, the page runs a separate solve that counts solutions up to two, with no node budget. A classic puzzle is displayed only if that count is exactly one and the clue count is exactly 17. A diagonal or anti-diagonal puzzle is displayed only if that count is exactly one under the variant rules.

## Run locally

```bash
python3 -m http.server 4173 --bind 127.0.0.1
```

Then open `http://127.0.0.1:4173`.

## Tests

```bash
node test/oracle.mjs
node test/variant-oracle.mjs
node test/variant-wasm.mjs diagonal 20000
node test/variant-wasm.mjs anti 20000
node test/variant-parallel.mjs diagonal 4 120000
node test/variant-parallel.mjs anti 4 120000
```

`test/oracle.mjs` checks the classic JavaScript verifier. `test/variant-oracle.mjs` checks the diagonal and anti-diagonal rules, including the example anti-diagonal puzzle. The page uses those verifiers on every generated puzzle.

To rebuild the WebAssembly modules:

```bash
clang --target=wasm32 -O3 -nostdlib -fno-builtin \
  -Wl,--no-entry -Wl,--export=run_search -Wl,--export=puzzle_ptr \
  -Wl,--export=solution_ptr -Wl,--export=best_clues \
  -Wl,--initial-memory=67108864 -Wl,--max-memory=134217728 \
  -Wl,-z,stack-size=1048576 \
  -o wasm/search17.wasm wasm/search17.c
```

Use the same command for `wasm/search_diag.c` and `wasm/search_anti.c`.
