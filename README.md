# Sudoku Super digger

A small website that searches for Sudoku puzzles from scratch in the browser.

The Kakuro page, `kakuro.html`, walks through Noggleworks' The Sum of All Christmases one logical step at a time. The steps are precomputed in `data/kakuro/walkthrough.json`.

- **Classic**: normal Sudoku rules.
- **Classic 16×16**: 16×16 grid. Each row, column, and 4×4 box contains the numbers 1 to 16 once. The board is stored as 256 tokens, shown as 16 rows.
- **Diagonal**: normal Sudoku rules, and digits may not repeat on either main diagonal.
- **Anti-diagonal**: normal Sudoku rules, and each marked diagonal uses exactly three digits. Each of its three triplets is a permutation of those same three digits.
- **Queen**: normal Sudoku rules, and no two 9s share a diagonal. Two cells share a diagonal when the absolute difference of their rows equals the absolute difference of their columns.
- **Dutch flatmates**: normal Sudoku rules, and every 5 has a 1 directly above it, a 9 directly below it, or both. A 5 in the top row must have a 9 directly below it. A 5 in the bottom row must have a 1 directly above it.
- **Pole Position**: normal Sudoku rules apply. Also, the first number in each row or column (i.e., the leftmost or topmost cell) indicates the position of the number 1 within that row or column.
- **Symmetric Sums**: normal Sudoku rules apply. The contents of any two cells in symmetrical positions about the centre of the grid sum to 10. For example, if R1C2 = 4, then R9C8 = 10 - 4 = 6.
- **Touchy**: normal Sudoku rules apply. Each cell must contain a digit that is orthogonally adjacent to at least one consecutive digit.
- **Quadro**: normal Sudoku rules apply. No 2x2 box may be all odd or all even.
- **One of each**: Normal sudoku rules apply. Also, digits along one diagonal cannot repeat, while digits along the other diagonal each appear three times. It is up to the solver to determine which diagonal follows which rule.
- **Double Diagonal**: Normal sudoku rules apply. Also, each of the four grey diagonals contains eight distinct numbers.
- **Hashtag**: Normal sudoku rules apply. Also, digits along each of the four indicated diagonals cannot repeat.
- **Anti-King**: Normal sudoku rules apply. Digits in diagonally adjacent cells cannot be the same.
- **Anti-Knight**: Normal sudoku rules apply. Cells separated by a (chess) knight's move cannot contain the same digit.
- **Anti-King and Anti-Knight**: Normal sudoku rules apply. Digits in diagonally adjacent cells cannot be the same. Also, cells separated by a (chess) knight's move cannot contain the same digit.
- **Anti-Knight or Anti-King**: Normal sudoku rules apply. Exactly one of the following two rules is true: (i) diagonally adjacent cells cannot contain the same digit, (ii) cells separated by a chess knight's move cannot contain the same digit. It is up to the solver to determine which of the two rules applies.
- **Entropy**: Normal sudoku rules apply. Also, every 2x2 set of cells in the grid must contain at least one high digit (789), one medium digit (456), and one low digit (123).
- **Anti-Battenburg**: Normal sudoku rules apply. In every 2x2 box, the two diagonals cannot simultaneously be odd-odd and even-even.
- **Windoku**: Normal sudoku rules apply. Also, the digits 1 through 9 must each appear exactly once in each shaded region.
- **Anti-Windoku**: Normal sudoku rules apply. In addition, each shaded region contains exactly four distinct digits.
- **Non-consecutive**: Normal sudoku rules apply. Numbers placed in orthogonally adjacent cells must not be consecutive.
- **Disjoint groups**: Normal sudoku rules apply. Also, cells in the same relative position of each 3×3 box form a disjoint group, which must contain the digits 1-9 without repeats.
- **Gattai slide**: Two overlapping 9×9 Sudoku grids sharing a 6×6 center (126 active cells). Normal sudoku rules apply independently to both 9×9 grids. The board is stored as a 144-character string on a 12×12 frame, with `.` in the inactive corners.
- **Gattai rectangle**: Two overlapping 9×9 Sudoku grids on a 12×9 board (108 active cells), sharing rows 4 through 9. Normal sudoku rules apply independently to both grids. The board is stored as a 108-character string.
- **Extended**: Extended Sudoku Version 2 on a 12×12 board. Twelve active 3×3 boxes leave 108 cells. Each of the 12 rows, 12 columns, and 12 active boxes contains the digits 1 to 9 once. The four black 3×3 boxes sit at 1-based origins `[1,10]`, `[4,4]`, `[7,7]`, and `[10,1]`. The board is stored as a 144-character string, with `.` for empty active cells and every black cell.
- **Either Or**: Normal 9×9 Sudoku with no cell givens. Each of the 144 orthogonal borders may carry a clue digit, and that digit must appear in at least one of the two cells that share the border. The puzzle is stored as a 144-character string of digits `0`–`9`: the first 72 characters are the horizontal borders in row-major order, and the last 72 are the vertical borders in column-major order.
- **Disjoint Grids**: Two 9×9 classic Sudoku grids, Grid A and Grid B. Each grid follows normal Sudoku rules, and matching cells cannot hold the same digit: `A[r,c] != B[r,c]`. The puzzle is stored as a 162-character string: Grid A row-major, then Grid B row-major, with `.` for empty cells. The clue count is the total of both grids.
- **Intersection Sums**: Normal 9×9 Sudoku with no cell givens. A clue in a cell is the sum of the digits in the orthogonally adjacent cells. The puzzle is stored as 81 comma-separated integers, with `0` for a blank cell.
- **Intersection Products**: Normal 9×9 Sudoku with no cell givens. A clue in a cell is the product of the digits in the orthogonally adjacent cells. The puzzle is stored as 81 comma-separated integers, with `0` for a blank cell.
- **Intersection Pencilmarks**: Normal 9×9 Sudoku with no cell givens. A clue in a cell lists the digits of the orthogonally adjacent cells in ascending order, such as `1337` or `399`. The puzzle is stored as 81 comma-separated integers, with `0` for a blank cell.
- **Pencilmark 2**: Normal 9×9 Sudoku. A cell is either empty or marked with exactly 2 candidates, and the solution digit must be one of those candidates. The puzzle is stored as 81 comma-separated cells, with `.` for an empty cell and two digits, such as `17`, for a marked cell. The older id `pencilmark` is accepted as Pencilmark 2.
- **Pencilmark 3**: The same rules as Pencilmark 2, except each marked cell holds exactly 3 candidates, such as `179`.
- **Sandwich**: Normal 9×9 Sudoku. A left clue is the sum of the digits strictly between 1 and 9 in that row, and a top clue is the same sum for that column. A clue of 0 means 1 and 9 are adjacent. The puzzle is stored as the 81-character inside grid, then left and top clues, then empty right and bottom sides, with `.` for a missing clue.
- **Edge difference**: Normal 9×9 Sudoku. A left clue is the absolute difference of the first and last digits of that row, and a top clue is the same difference for that column. Clues range from 1 to 8. The puzzle string uses the same inside and four-side layout as Sandwich.
- **Skyscraper**: Normal 9×9 Sudoku. Each digit is a building of that height, and an outside clue counts the buildings visible from that side. Clues range from 1 to 9 and may appear on the left, top, right, and bottom. The puzzle string lists the inside grid and those four sides.
- **X-sums**: Normal 9×9 Sudoku. An outside clue is the sum of the first X digits seen from that side, where X is the first digit and that digit is included. Clues range from 1 to 45 and may appear on all four sides.
- **Sum before nine**: Normal 9×9 Sudoku. An outside clue is the sum of the digits before the 9, seen from that side, excluding the 9. Clues range from 0 to 36. A clue of 0 means the 9 is first, and 0 is distinct from a missing clue.

The site does not store or download a catalogue of known puzzles. Every puzzle is searched for in the browser. The search does not stop at a preset clue count.

## Use

Choose a variant from the grouped list, then press **Generate puzzle**. You can optionally enter a **Starting grid** first, either by typing digits into the cells or by pasting a string. Spaces and line breaks are ignored. Use `1`–`9` for givens and `.` or `0` for empty cells. The cells and the text box stay in sync. On Gattai slide, the 18 inactive corner cells cannot be edited. A 9×9 variant expects 81 characters, Gattai slide expects 144, Gattai rectangle expects 108, Disjoint Grids expects 162, and Classic 16×16 expects 256 tokens with numbers 1 to 16. On Classic 16×16, typing `1` and then `0`–`6` in the same cell enters `10`–`16`. A completed grid must satisfy the selected variant. A partial grid is solved under that variant: an unsolvable grid is rejected, a unique puzzle is rated and shown as the starting board, and a grid with several completions seeds the search from one valid solution. The search then digs and mutates from that seed. Leave the box empty to keep the usual random search. **Clear** empties the starting grid. On Either Or, the starting grid is the 144 border clues, edited by clicking a border badge. On Extended, the four black boxes cannot be edited. On Disjoint Grids, the starting grid is two 9×9 boards, Grid A and Grid B, edited cell by cell or as a 162-character string. On Intersection Sums, Intersection Products, and Intersection Pencilmarks, the starting grid is the 81 cell clues, edited cell by cell or as 81 comma-separated integers. On Pencilmark 2 and Pencilmark 3, the starting grid is the 81 marks, edited cell by cell or as 81 comma-separated cells. A completed 81-digit solution can also seed either Pencilmark search. On Sandwich, Edge difference, Skyscraper, X-sums, and Sum before nine, the starting grid includes the inside cells and the outside clues, edited by clicking a cell or a clue, or by pasting the puzzle string. A missing outside clue imposes no constraint. The groups are Classic, Diagonals, Chess, 2x2 subgrids, Extra regions, Overlapping, Miscellaneous, Intersection, and Edges. The site searches 38 variants. One search runs at a time. It keeps looking for a puzzle with fewer givens than the best one found so far, and it keeps looking for other puzzles with that same clue count. Press **Stop** to end the search. The best board stays on the page.

Each 9×9 grid is rated with the same difficulty engine used by Diagonalize My Sudoku, with Empty Rectangle enabled. Gattai slide and Gattai rectangle are rated with the GattaiSudoku walkthrough scores and tiers. Either Or, Extended, Disjoint Grids, Intersection Sums, Intersection Products, Intersection Pencilmarks, Pencilmark 2, Pencilmark 3, Sandwich, Edge difference, Skyscraper, X-sums, and Sum before nine are rated with walkthrough scores for their own rules. Intersection clue steps add 10, intersection locked candidates add 50, and brute force adds 10000. Disjoint Grids uses the DisjointGridsSudoku walkthrough, summing Grid A and Grid B. The rating is a tier and a score, such as `Hard (442)`. The page shows a new board only when it has fewer clues than the board on screen, or when it has the same number of clues and a strictly lower difficulty score. A board with fewer clues replaces the current board even if its score is higher. A board with the same clue count and an equal or higher score is left aside.

Each time the displayed board changes, the page records that grid in the history list, with its clue count, difficulty rating, and elapsed time. Clue-count reductions are also shown as a chain, such as `21→20→19→18`.

The page shows one board: the best puzzle found so far. It is drawn as a puzzle grid, with the completed solution beside it, and as an 81-character string with `.` for empty cells. Gattai slide uses a 12×12 side-by-side layout and a 144-character string. Inactive corners stay blank, and the shared 6×6 overlap is lightly tinted. Gattai rectangle uses a 12×9 layout and a 108-character string, with the shared 6×9 band tinted. Extended uses a 12×12 layout with dark blocked boxes and a 144-character string. Either Or draws a 9×9 board with black border-clue badges on the edges and a 144-character string. Disjoint Grids draws Puzzle Grid A and Puzzle Grid B beside Solution Grid A and Solution Grid B, shows the clue split as `Total (A + B)`, and uses a 162-character string. Intersection Sums, Intersection Products, and Intersection Pencilmarks draw each clue as small black text in the corner of its cell, fill the solution digits in blue, and use 81 comma-separated integers. Pencilmark 2 and Pencilmark 3 draw each mark as small black candidate digits, fill the solution digits in blue, and use 81 comma-separated cells. In the solution grid, marks stay black and the filled digits are blue. Sandwich, Edge difference, Skyscraper, X-sums, and Sum before nine draw the outside clues around the grid. Given digits and outside clues stay black, and filled solution digits are blue. The objective is the number of inside givens plus the number of outside clues present. The difficulty rating is shown with the board. **Copy 81-char string** copies the 9×9 string, **Copy 144-char string** copies the Gattai slide, Extended, or Either Or string, **Copy 108-char string** copies the Gattai rectangle string, **Copy 162-char string** copies the Disjoint Grids string, **Copy clue string** copies the Intersection clue string, and **Copy Pencilmark 2 string** or **Copy Pencilmark 3 string** copies that Pencilmark string, and the Edges variants copy their inside-and-clue string. **Copy image** copies the puzzle grid as a PNG. For the overlapping variants, Classic 16×16, Either Or, Extended, the Intersection variants, Pencilmark 2, Pencilmark 3, and the Edges variants, the image shows the puzzle and the solution side by side, with a header naming the variant. For Disjoint Grids, the image shows both puzzle grids and both completed solutions. If the browser cannot put an image on the clipboard, the page downloads the image and says so.

A shown puzzle is displayed only after the page recounts its clues, confirms a single solution under the chosen rules, and rates its difficulty.

In three-minute browser runs on this machine, the best boards were 17 clues for Classic, 13 for Diagonal, 11 for Anti-diagonal, and 16 for Queen. Each search was still running at three minutes and stopped only when Stop was pressed. A Dutch flatmates browser run reached 13 clues at 0.92 s, with the chain `18→17→15→14→13`, and was still searching at 91 s when Stop was pressed. A Pole Position browser run reached 8 clues at 17.1 s, with the chain `13→12→11→10→9→8`, and was still searching at 100.6 s when Stop was pressed. A Symmetric Sums browser run reached 9 clues at 0.73 s, with the chain `12→11→10→9`, and was still searching at 100.4 s when Stop was pressed. A Touchy browser run reached 9 clues, Nightmare (81326), with the chain `12→11→10→9`, and was still searching at 75.4 s when Stop was pressed. A Quadro browser run reached 15 clues, Easy (468), with the chain `22→18→17→16→15`, and was still searching at 76.4 s when Stop was pressed. The searches are random, so another run can take a different path.

## How generation works

The browser runs the searches compiled to WebAssembly, with one worker per processor core inside the single search. Sandwich, Edge difference, Skyscraper, X-sums, and Sum before nine use a JavaScript search in those same workers. Each search starts from a random full grid with every outside clue present, then drops inside digits and outside clues while an exact checker keeps the puzzle unique. The method is:

1. Fill a random complete grid that obeys the chosen rules.
2. Dig clues in random order, keeping a removal only when the puzzle still has one solution. The result is a minimal puzzle.
3. Make exact sideways moves. Remove one clue and enumerate every solution of what remains. If some empty cell and digit appears in exactly one of those solutions, putting that digit back gives a different unique puzzle with the same number of clues.
4. Make exact reductions. Remove two clues and enumerate every solution. If some cell and digit appears in exactly one solution, adding it lowers the clue count by one.
5. When the search stalls, remove a few clues, take an alternative solution of the loosened puzzle, rebuild a unique puzzle around that solution, and dig again.
6. Make small changes to puzzles this search has already found, especially puzzles at the best clue count and one clue above it. The changes swap two digits, rename the digits, move a clue to another cell and fill that cell from the puzzle's own solution, or change one clue to a different digit. A changed puzzle is kept only when it still has exactly one solution under the chosen rules. If it has several solutions, clues from one of those solutions are put back until only one solution remains. The result is then dug down, and puzzles at the best clue count, one above it, or fewer are put back into the search. No outside catalogue is used.

Solution enumeration used during the search can stop early if it hits a solution cap or a node budget. An early stop is treated as incomplete. Counts from an incomplete enumeration are never used to claim that a cell and digit are unique. The separate uniqueness check used before a puzzle is shown, and before a changed puzzle is kept, counts solutions with no node budget.

Classic 16×16 uses a separate evolutionary search. It scores a near-miss by the sum of the squares of the remaining candidate counts, changes the puzzle and its solution together, and uses a bounded exact solver to rescue a near-miss that logic cannot finish. Each browser worker runs that search on its own. If a worker stays above 61 clues for about 20 minutes, that worker starts a new lineage. A worker already at 59 to 61 clues keeps going from its current best. The page still shows a board only after a separate uniqueness check.

Before a puzzle is shown, the page runs a separate solve that counts solutions up to two, with no node budget. The puzzle is displayed only if that count is exactly one under the chosen rules. The search also reports newly found distinct puzzles that match the current best clue count, so the page can keep the easier one. Rating runs in a separate worker, using the matching variant rules for all 28 variants. Windoku is checked with the four shaded regions and the five houses that follow from them. One of each counts solutions in both diagonal orientations. Anti-Knight or Anti-King keeps a solution when either chess rule holds, and counts the same grid once.

The rating engine is an adapted derivative of sudokUI's GPL-3.0 Sudoku rating engine. See `LICENSE.reference`.

## Run locally

```bash
python3 -m http.server 4173 --bind 127.0.0.1
```

Then open `http://127.0.0.1:4173`.

## Tests

```bash
node test/oracle.mjs
node test/variant-oracle.mjs
node test/rating.mjs
node test/gattai.mjs
node test/disjoint-grids.mjs
node test/intersection.mjs
node test/variant-wasm.mjs queen 20000
node test/variant-wasm.mjs dutch 20000
node test/variant-wasm.mjs pole 20000
node test/variant-wasm.mjs sums 20000
node test/variant-wasm.mjs touchy 20000
node test/variant-wasm.mjs quadro 20000
node test/variant-wasm.mjs one-of-each 12000
node test/variant-wasm.mjs double-diagonal 12000
node test/variant-wasm.mjs hashtag 12000
node test/variant-wasm.mjs anti-king 12000
node test/variant-wasm.mjs anti-knight 12000
node test/variant-wasm.mjs anti-king-and-anti-knight 12000
node test/variant-wasm.mjs anti-knight-or-anti-king 12000
node test/variant-wasm.mjs entropy 12000
node test/variant-wasm.mjs anti-battenburg 12000
node test/variant-wasm.mjs windoku 12000
node test/variant-wasm.mjs anti-windoku 12000
node test/variant-wasm.mjs non-consecutive 12000
node test/variant-wasm.mjs disjoint-groups 12000
```

`test/oracle.mjs` checks the classic JavaScript verifier. `test/variant-oracle.mjs` checks the variant rules, including the example puzzles for the earlier variants and an engine comparison for One of each, Double Diagonal, Hashtag, Anti-King, Anti-Knight, Anti-King and Anti-Knight, Anti-Knight or Anti-King, Entropy, Anti-Battenburg, Windoku, Anti-Windoku, Non-consecutive, and Disjoint groups.

To rebuild the WebAssembly modules:

```bash
clang --target=wasm32 -O3 -nostdlib -fno-builtin \
  -Wl,--no-entry -Wl,--export=run_search -Wl,--export=puzzle_ptr \
  -Wl,--export=solution_ptr -Wl,--export=best_clues \
  -Wl,--initial-memory=67108864 -Wl,--max-memory=134217728 \
  -Wl,-z,stack-size=1048576 \
  -o wasm/search17.wasm wasm/search17.c
```

Use the same command for `wasm/search_diag.c`, `wasm/search_anti.c`, `wasm/search_queen.c`, `wasm/search_dutch.c`, `wasm/search_pole.c`, `wasm/search_sums.c`, `wasm/search_touchy.c`, and `wasm/search_quadro.c`.

The thirteen later variants share `wasm/search_extra.c`. Compile each one with `-DVARIANT=` and its number: 1 One of each, 2 Double Diagonal, 3 Hashtag, 4 Anti-King, 5 Anti-Knight, 6 Anti-King and Anti-Knight, 7 Anti-Knight or Anti-King, 8 Entropy, 9 Anti-Battenburg, 10 Windoku, 11 Anti-Windoku, 12 Non-consecutive, 13 Disjoint groups.

Gattai slide uses `wasm/search_gattai.c` and the same clang command, writing `wasm/search_gattai.wasm`. Gattai rectangle uses `wasm/search_gattai_rect.c`, writing `wasm/search_gattai_rect.wasm`. Classic 16×16 uses `wasm/search_classic16.c`, writing `wasm/search_classic16.wasm`. Either Or uses `wasm/search_either_or.c`, writing `wasm/search_either_or.wasm`. Extended uses `wasm/search_extended.c`, writing `wasm/search_extended.wasm`. Disjoint Grids uses `wasm/search_disjoint_grids.c`, writing `wasm/search_disjoint_grids.wasm`. Intersection Sums, Intersection Products, and Intersection Pencilmarks share `wasm/search_intersection.c`, writing `wasm/search_intersection.wasm`. Pencilmark 2 and Pencilmark 3 share `wasm/search_pencilmark.c`, writing `wasm/search_pencilmark.wasm`. Those later builds also export `memcpy` and `memset`. Classic 16×16 also exports `seed_solution_ptr`, `seed_puzzle_ptr`, `set_seed_mode`, and `reset_search_state`. The Intersection build also exports `set_clue_mode`. The Pencilmark build also exports `seed_solution_ptr`, `seed_puzzle_ptr`, `set_seed_mode`, and `set_mark_size`.
