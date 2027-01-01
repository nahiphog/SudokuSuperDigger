#!/usr/bin/env python3
"""Build a sound step-by-step walkthrough for The Sum of All Christmases."""

import json
from itertools import combinations as icomb
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GRID = json.loads((ROOT / "data/kakuro/grid.json").read_text())
SOLUTION = json.loads((ROOT / "data/kakuro/solution_digits.json").read_text())

CELLS = [tuple(cell) for cell in GRID["white_cells"]]
INDEX = {cell: i for i, cell in enumerate(CELLS)}
RUNS = []
for run in GRID["runs"]:
    RUNS.append(
        {
            "dir": run["direction"],
            "clue": tuple(run["clue"]),
            "sum": run["sum"],
            "cells": [INDEX[tuple(cell)] for cell in run["cells"]],
            "coords": [tuple(cell) for cell in run["cells"]],
        }
    )
CELL_RUNS = [[] for _ in CELLS]
for run_index, run in enumerate(RUNS):
    for cell in run["cells"]:
        CELL_RUNS[cell].append(run_index)

N = len(CELLS)
ALL = 0x1FF
COMBO_CACHE = {}


def bits(mask):
    return [digit for digit in range(1, 10) if mask & (1 << (digit - 1))]


def popcount(mask):
    return mask.bit_count()


def combinations(length, total):
    key = (length, total)
    cached = COMBO_CACHE.get(key)
    if cached is not None:
        return cached
    found = []

    def rec(start, left, remain, mask):
        if left == 0:
            if remain == 0:
                found.append(mask)
            return
        for digit in range(start, 10):
            if digit > remain:
                break
            rec(digit + 1, left - 1, remain - digit, mask | (1 << (digit - 1)))

    rec(1, length, total, 0)
    COMBO_CACHE[key] = found
    return found


def cell_name(index):
    row, col = CELLS[index]
    return f"R{row}C{col}"


def sentence_run(run_index):
    name = run_name(run_index)
    return name[0].upper() + name[1:]


def run_name(run_index):
    run = RUNS[run_index]
    direction = "across" if run["dir"] == "across" else "down"
    start = cell_name(run["cells"][0])
    end = cell_name(run["cells"][-1])
    clue_row, clue_col = run["clue"]
    return f"{direction} {run['sum']} at R{clue_row}C{clue_col} ({start} to {end})"


def digit_list(mask):
    values = bits(mask)
    if not values:
        return "none"
    if len(values) == 1:
        return str(values[0])
    return ", ".join(str(value) for value in values[:-1]) + f" and {values[-1]}"


def combo_text(masks):
    parts = ["{" + ",".join(str(digit) for digit in bits(mask)) + "}" for mask in masks]
    if len(parts) <= 8:
        return ", ".join(parts)
    return f"{len(parts)} combinations"


class Contradiction(Exception):
    def __init__(self, message):
        super().__init__(message)
        self.message = message


def placed_mask(cands, run):
    mask = 0
    total = 0
    for cell in run["cells"]:
        if popcount(cands[cell]) == 1:
            if mask & cands[cell]:
                raise Contradiction(f"{run_name(RUNS.index(run))} repeats a digit")
            mask |= cands[cell]
            total += cands[cell].bit_length()
    return mask, total


def remaining_combos(cands, run):
    used, placed_sum = placed_mask(cands, run)
    open_count = sum(1 for cell in run["cells"] if popcount(cands[cell]) != 1)
    if open_count == 0:
        if placed_sum != run["sum"]:
            raise Contradiction(f"{run_name(RUNS.index(run))} is filled but does not sum to {run['sum']}")
        return [], used
    kept = []
    for mask in combinations(len(run["cells"]), run["sum"]):
        if (mask & used) != used:
            continue
        rest = mask & ~used
        if rest.bit_count() != open_count:
            continue
        kept.append(mask)
    if not kept:
        raise Contradiction(
            f"{run_name(RUNS.index(run))} has no combination left for the digits already placed"
        )
    return kept, used


def required_digits(cands, run):
    kept, used = remaining_combos(cands, run)
    if not kept:
        return 0, used
    required = 0x1FF
    union = 0
    for mask in kept:
        rest = mask & ~used
        required &= rest
        union |= rest
    return required, union


def clone(cands):
    return cands.copy()


def diff_eliminations(before, after):
    removed = []
    for index in range(N):
        lost = before[index] & ~after[index]
        if lost and popcount(after[index]) != 1:
            row, col = CELLS[index]
            removed.append({"row": row, "col": col, "digits": bits(lost)})
        elif lost and popcount(before[index]) > 1 and popcount(after[index]) == 1:
            # placement records the digit separately; leftover removals still matter
            row, col = CELLS[index]
            removed.append({"row": row, "col": col, "digits": bits(lost)})
    return removed


def new_placements(before, after):
    placed = []
    for index in range(N):
        if popcount(before[index]) > 1 and popcount(after[index]) == 1:
            row, col = CELLS[index]
            placed.append({"row": row, "col": col, "digit": after[index].bit_length()})
    return placed


def assert_sound(cands, label):
    for index, (row, col) in enumerate(CELLS):
        digit = SOLUTION[row - 1][col - 1]
        if not (cands[index] & (1 << (digit - 1))):
            raise SystemExit(f"unsound {label} at R{row}C{col}: lost {digit}")


def step_record(technique, explanation, before, after, cells, runs):
    return {
        "technique": technique,
        "explanation": explanation,
        "cells": [{"row": CELLS[i][0], "col": CELLS[i][1]} for i in cells],
        "runs": runs,
        "placed": new_placements(before, after),
        "eliminated": diff_eliminations(before, after),
    }


def find_combination_step(cands):
    for run_index, run in enumerate(RUNS):
        kept, used = remaining_combos(cands, run)
        if not kept:
            continue
        union = 0
        for mask in kept:
            union |= mask & ~used
        before = clone(cands)
        changed_cells = []
        for cell in run["cells"]:
            if popcount(cands[cell]) == 1:
                continue
            allowed = cands[cell] & union & ~used
            if not allowed:
                raise Contradiction(f"{cell_name(cell)} has no digit left in {run_name(run_index)}")
            if allowed != cands[cell]:
                cands[cell] = allowed
                changed_cells.append(cell)
        if changed_cells:
            rests = [mask & ~used for mask in kept]
            explanation = (
                f"{sentence_run(run_index)} can still use {combo_text(rests)}. "
                f"Digits outside those combinations cannot go in "
                + ", ".join(cell_name(cell) for cell in changed_cells)
                + "."
            )
            return step_record(
                "Run combinations",
                explanation,
                before,
                cands,
                changed_cells,
                [run_index],
            )
        cands[:] = before
    # Cross-run: a digit placed in one run is removed from the crossing run.
    for run_index, run in enumerate(RUNS):
        before = clone(cands)
        changed_cells = []
        used = 0
        for cell in run["cells"]:
            if popcount(cands[cell]) == 1:
                used |= cands[cell]
        for cell in run["cells"]:
            if popcount(cands[cell]) > 1 and (cands[cell] & used):
                cands[cell] &= ~used
                if not cands[cell]:
                    raise Contradiction(f"{cell_name(cell)} has no digit left")
                changed_cells.append(cell)
        if changed_cells:
            explanation = (
                f"In {run_name(run_index)}, a digit already placed in the run cannot be repeated, "
                f"so it is removed from " + ", ".join(cell_name(cell) for cell in changed_cells) + "."
            )
            return step_record(
                "Cross-run intersection",
                explanation,
                before,
                cands,
                changed_cells,
                [run_index],
            )
        cands[:] = before
    return None


def find_single_step(cands):
    for index in range(N):
        if popcount(cands[index]) == 1:
            continue
    for run_index, run in enumerate(RUNS):
        required, _union = required_digits(cands, run)
        for digit in bits(required):
            bit = 1 << (digit - 1)
            spots = [cell for cell in run["cells"] if cands[cell] & bit]
            if not spots:
                raise Contradiction(f"{digit} has nowhere to go in {run_name(run_index)}")
            if len(spots) == 1 and popcount(cands[spots[0]]) > 1:
                before = clone(cands)
                cell = spots[0]
                cands[cell] = bit
                explanation = (
                    f"{digit} is required in {run_name(run_index)} and {cell_name(cell)} is the only "
                    f"cell in that run that can still take it, so {cell_name(cell)} is {digit}."
                )
                return step_record("Hidden single", explanation, before, cands, [cell], [run_index])
    for index in range(N):
        if popcount(cands[index]) == 1:
            # already placed; peer removal is handled as cross-run intersection
            continue
    for index in range(N):
        if popcount(cands[index]) != 1:
            # naked single is a cell reduced to one candidate that we then confirm as placed.
            # Candidates with one bit are treated as placed already.
            pass
    # A cell reduced to one candidate is already a placement in this model.
    # Emit a naked-single step only when we want the explanation after a reduction.
    return None


def mark_naked_singles(cands, pending):
    """Turn newly reduced singletons into explained placement steps."""
    for index in pending:
        if popcount(cands[index]) == 1:
            digit = cands[index].bit_length()
            before = clone(cands)
            # already placed in candidate state; record an explanatory step with no further change
            explanation = (
                f"{cell_name(index)} has only {digit} left after the earlier eliminations, "
                f"so it is placed."
            )
            return {
                "technique": "Naked single",
                "explanation": explanation,
                "cells": [{"row": CELLS[index][0], "col": CELLS[index][1]}],
                "runs": CELL_RUNS[index][:],
                "placed": [{"row": CELLS[index][0], "col": CELLS[index][1], "digit": digit}],
                "eliminated": [],
                "_index": index,
            }
    return None


def find_subset_step(cands):
    for run_index, run in enumerate(RUNS):
        open_cells = [cell for cell in run["cells"] if popcount(cands[cell]) > 1]
        for size in (2, 3, 4):
            if len(open_cells) <= size:
                continue
            for group in icomb(open_cells, size):
                union = 0
                for cell in group:
                    union |= cands[cell]
                if union.bit_count() != size:
                    continue
                before = clone(cands)
                changed_cells = []
                for cell in open_cells:
                    if cell not in group and (cands[cell] & union):
                        cands[cell] &= ~union
                        if not cands[cell]:
                            raise Contradiction(f"{cell_name(cell)} has no digit left")
                        changed_cells.append(cell)
                if changed_cells:
                    explanation = (
                        f"In {run_name(run_index)}, "
                        + ", ".join(cell_name(cell) for cell in group)
                        + f" together can only be {digit_list(union)}. Those digits cannot also appear in "
                        + ", ".join(cell_name(cell) for cell in changed_cells)
                        + "."
                    )
                    technique = "Naked pair" if size == 2 else "Naked subset"
                    return step_record(
                        technique,
                        explanation,
                        before,
                        cands,
                        list(group) + changed_cells,
                        [run_index],
                    )
                cands[:] = before
        required, _union = required_digits(cands, run)
        req = bits(required)
        positions = {digit: [cell for cell in run["cells"] if cands[cell] & (1 << (digit - 1))] for digit in req}
        for size in (2, 3):
            if len(req) < size:
                continue
            for group in icomb(req, size):
                spots = set()
                for digit in group:
                    spots.update(positions[digit])
                if len(spots) != size:
                    continue
                mask = 0
                for digit in group:
                    mask |= 1 << (digit - 1)
                before = clone(cands)
                changed_cells = []
                for cell in spots:
                    if cands[cell] & ~mask:
                        cands[cell] &= mask
                        if not cands[cell]:
                            raise Contradiction(f"{cell_name(cell)} has no digit left")
                        changed_cells.append(cell)
                if changed_cells:
                    explanation = (
                        f"In {run_name(run_index)}, the required digits {digit_list(mask)} can only go in "
                        + ", ".join(cell_name(cell) for cell in sorted(spots))
                        + ", so those cells cannot take any other digit."
                    )
                    technique = "Hidden pair" if size == 2 else "Hidden subset"
                    return step_record(
                        technique,
                        explanation,
                        before,
                        cands,
                        sorted(spots),
                        [run_index],
                    )
                cands[:] = before
    return None


def run_support(cands, run):
    cells = run["cells"]
    length = len(cells)
    support = [0] * length
    alive = False
    for combo in combinations(length, run["sum"]):
        local = [cands[cell] & combo for cell in cells]
        if not all(local):
            continue
        forward = [set() for _ in range(length + 1)]
        forward[0].add(0)
        for i in range(length):
            for mask in forward[i]:
                opts = local[i] & (combo ^ mask)
                while opts:
                    bit = opts & -opts
                    opts -= bit
                    forward[i + 1].add(mask | bit)
        if combo not in forward[length]:
            continue
        alive = True
        backward = [set() for _ in range(length + 1)]
        backward[length].add(combo)
        for i in range(length - 1, -1, -1):
            for mask in forward[i]:
                opts = local[i] & (combo ^ mask)
                good = 0
                while opts:
                    bit = opts & -opts
                    opts -= bit
                    if (mask | bit) in backward[i + 1]:
                        good |= bit
                if good:
                    backward[i].add(mask)
                    support[i] |= good
    if not alive:
        raise Contradiction(f"{run_name(RUNS.index(run))} has no placement consistent with the current candidates")
    return support


def find_permutation_step(cands):
    for run_index, run in enumerate(RUNS):
        support = run_support(cands, run)
        before = clone(cands)
        changed_cells = []
        for offset, cell in enumerate(run["cells"]):
            if not support[offset]:
                raise Contradiction(f"{cell_name(cell)} has no digit left in {run_name(run_index)}")
            if cands[cell] & ~support[offset]:
                cands[cell] &= support[offset]
                changed_cells.append(cell)
        if changed_cells:
            explanation = (
                f"Every way of filling {run_name(run_index)} with the current candidates rules out some digits in "
                + ", ".join(cell_name(cell) for cell in changed_cells)
                + "."
            )
            return step_record("Run permutation", explanation, before, cands, changed_cells, [run_index])
        cands[:] = before
    return None


def find_locked_step(cands):
    for run_index, run in enumerate(RUNS):
        required, _union = required_digits(cands, run)
        for digit in bits(required):
            bit = 1 << (digit - 1)
            spots = [cell for cell in run["cells"] if cands[cell] & bit]
            if not spots:
                raise Contradiction(f"{digit} has nowhere to go in {run_name(run_index)}")
            shared = None
            for cell in spots:
                perp = [other for other in CELL_RUNS[cell] if RUNS[other]["dir"] != run["dir"]]
                if len(perp) != 1:
                    shared = set()
                    break
                shared = {perp[0]} if shared is None else shared & {perp[0]}
            if not shared or len(shared) != 1:
                continue
            other_index = next(iter(shared))
            other = RUNS[other_index]
            spotset = set(spots)
            before = clone(cands)
            changed_cells = []
            for cell in other["cells"]:
                if cell in spotset:
                    continue
                if cands[cell] == bit:
                    raise Contradiction(
                        f"{digit} is already placed at {cell_name(cell)}, but {run_name(run_index)} still needs it"
                    )
                if popcount(cands[cell]) > 1 and (cands[cell] & bit):
                    cands[cell] &= ~bit
                    if not cands[cell]:
                        raise Contradiction(f"{cell_name(cell)} has no digit left")
                    changed_cells.append(cell)
            if changed_cells:
                explanation = (
                    f"{digit} is required in {run_name(run_index)}, and every cell that can still take it also lies in "
                    f"{run_name(other_index)}. That crossing run will use {digit} in the shared cells, so {digit} is removed from "
                    + ", ".join(cell_name(cell) for cell in changed_cells)
                    + "."
                )
                return step_record(
                    "Locked candidates",
                    explanation,
                    before,
                    cands,
                    spots + changed_cells,
                    [run_index, other_index],
                )
            cands[:] = before
    return None


def band_groups(axis):
    limit = 26 if axis == "row" else 22
    groups = []
    for start in range(1, limit + 1):
        for end in range(start, limit + 1):
            if axis == "row":
                cover = [
                    index
                    for index, run in enumerate(RUNS)
                    if run["dir"] == "across" and start <= run["coords"][0][0] <= end
                ]
            else:
                cover = [
                    index
                    for index, run in enumerate(RUNS)
                    if run["dir"] == "down" and start <= run["coords"][0][1] <= end
                ]
            if cover:
                groups.append((axis, start, end, cover))
    return groups


BANDS = band_groups("row") + band_groups("col")


def find_innie_step(cands):
    for axis, start, end, cover in BANDS:
        covered_cells = set()
        for run_index in cover:
            covered_cells.update(RUNS[run_index]["cells"])
        other_dir = "down" if axis == "row" else "across"
        contained = []
        filled = set()
        for run_index, run in enumerate(RUNS):
            if run["dir"] != other_dir:
                continue
            if all(cell in covered_cells for cell in run["cells"]):
                contained.append(run_index)
                filled.update(run["cells"])
        outies = [cell for cell in covered_cells if cell not in filled]
        if not (1 <= len(outies) <= 3):
            continue
        target = sum(RUNS[i]["sum"] for i in cover) - sum(RUNS[i]["sum"] for i in contained)
        domains = [bits(cands[cell]) for cell in outies]
        possible = [0] * len(outies)
        found = False

        def rec(i, remain, chosen):
            nonlocal found
            if i == len(outies):
                if remain == 0:
                    found = True
                    for k, digit in enumerate(chosen):
                        possible[k] |= 1 << (digit - 1)
                return
            for digit in domains[i]:
                if digit <= remain:
                    chosen.append(digit)
                    rec(i + 1, remain - digit, chosen)
                    chosen.pop()

        rec(0, target, [])
        if not found:
            raise Contradiction("an innie/outie sum has no remaining digits")
        before = clone(cands)
        changed_cells = []
        for k, cell in enumerate(outies):
            if cands[cell] & ~possible[k]:
                cands[cell] &= possible[k]
                if not cands[cell]:
                    raise Contradiction(f"{cell_name(cell)} has no digit left")
                changed_cells.append(cell)
        if changed_cells:
            band = f"rows {start} to {end}" if axis == "row" else f"columns {start} to {end}"
            explanation = (
                f"In {band}, the covering runs sum to {sum(RUNS[i]['sum'] for i in cover)} and the fully contained "
                f"crossing runs sum to {sum(RUNS[i]['sum'] for i in contained)}. The leftover cells "
                + ", ".join(cell_name(cell) for cell in outies)
                + f" must therefore sum to {target}, which removes candidates from "
                + ", ".join(cell_name(cell) for cell in changed_cells)
                + "."
            )
            return step_record(
                "Sum difference",
                explanation,
                before,
                cands,
                outies,
                cover + contained,
            )
        cands[:] = before
    return None


def logic_finders():
    return [
        find_combination_step,
        find_single_step,
        find_subset_step,
        find_permutation_step,
        find_locked_step,
        find_innie_step,
    ]


def propagate_silent(cands):
    """Apply logical techniques until a fixpoint. Return a contradiction message or None."""
    try:
        guard = 0
        while guard < 4000:
            guard += 1
            progressed = False
            for finder in logic_finders():
                step = finder(cands)
                if step:
                    progressed = True
                    break
            # naked placements are implicit once a candidate mask has one bit
            if not progressed:
                # peer cleanup may still be pending if a finder left a singleton without removing peers
                cleaned = find_combination_step(cands)
                if cleaned:
                    progressed = True
            if not progressed:
                return None
        return "logical propagation did not settle"
    except Contradiction as err:
        return err.message


def find_forcing_step(cands):
    order = sorted(
        (index for index in range(N) if popcount(cands[index]) > 1),
        key=lambda index: (popcount(cands[index]), index),
    )
    for index in order:
        for digit in bits(cands[index]):
            trial = clone(cands)
            trial[index] = 1 << (digit - 1)
            reason = propagate_silent(trial)
            if reason:
                before = clone(cands)
                cands[index] &= ~(1 << (digit - 1))
                if not cands[index]:
                    raise Contradiction(f"{cell_name(index)} has no digit left")
                explanation = (
                    f"Assume {cell_name(index)} is {digit}. Propagating combinations, singles, subsets, "
                    f"permutations, locked candidates and sum differences then fails: {reason}. "
                    f"So {cell_name(index)} cannot be {digit}."
                )
                return step_record(
                    "Forcing chain",
                    explanation,
                    before,
                    cands,
                    [index],
                    CELL_RUNS[index][:],
                )
    return None


def build():
    cands = [ALL] * N
    steps = []
    explained = set()
    guard = 0
    while len(explained) < N:
        guard += 1
        if guard > 20000:
            raise SystemExit("walkthrough did not finish")
        pending = [
            index
            for index in range(N)
            if popcount(cands[index]) == 1 and index not in explained
        ]
        if pending:
            step = mark_naked_singles(cands, pending)
            explained.add(step["_index"])
            del step["_index"]
            steps.append(step)
            assert_sound(cands, step["technique"])
            continue
        step = None
        try:
            for finder in logic_finders():
                step = finder(cands)
                if step:
                    break
        except Contradiction as err:
            raise SystemExit(f"contradiction on the main line: {err.message}")
        if not step:
            step = find_forcing_step(cands)
        if not step:
            unsolved = [cell_name(i) for i in range(N) if popcount(cands[i]) > 1]
            raise SystemExit("stuck with unsolved cells: " + ", ".join(unsolved[:12]))
        if step["technique"] not in ("Hidden single", "Naked single"):
            # A cell reduced to one candidate is placed on the following naked-single step.
            step["placed"] = []
        for placed in step["placed"]:
            explained.add(INDEX[(placed["row"], placed["col"])])
        assert_sound(cands, step["technique"])
        steps.append(step)

    # Final placements must match the known solution.
    for index, (row, col) in enumerate(CELLS):
        if cands[index].bit_length() != SOLUTION[row - 1][col - 1]:
            raise SystemExit(f"final mismatch at R{row}C{col}")

    counts = {}
    for step in steps:
        counts[step["technique"]] = counts.get(step["technique"], 0) + 1
    payload = {
        "title": GRID["title"],
        "setter": "Noggleworks",
        "source": "https://forum.ukpuzzles.org/viewtopic.php?t=2912",
        "rows": GRID["rows"],
        "cols": GRID["cols"],
        "layout": GRID["layout"],
        "clueCells": GRID["clue_cells"],
        "blackCells": GRID["black_cells"],
        "whiteCells": GRID["white_cells"],
        "runs": [
            {
                "direction": run["direction"],
                "clue": run["clue"],
                "sum": run["sum"],
                "cells": run["cells"],
            }
            for run in GRID["runs"]
        ],
        "steps": steps,
        "summary": {
            "steps": len(steps),
            "techniques": counts,
            "forcingChains": counts.get("Forcing chain", 0),
            "trialSteps": counts.get("Trial and error", 0),
        },
    }
    out = ROOT / "data/kakuro/walkthrough.json"
    out.write_text(json.dumps(payload, separators=(",", ":")))
    print(json.dumps(payload["summary"], indent=2))
    print("wrote", out, "bytes", out.stat().st_size)


if __name__ == "__main__":
    build()
