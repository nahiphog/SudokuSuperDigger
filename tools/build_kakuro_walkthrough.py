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


def must_digits(cands, run):
    """Digits that every combination still compatible with the candidates must use."""
    combos = viable_combos(cands, run)
    if not combos:
        if any(popcount(cands[cell]) != 1 for cell in run["cells"]):
            raise Contradiction(
                f"{run_name(RUNS.index(run))} has no combination consistent with the current candidates"
            )
        return 0
    required = 0x1FF
    used = 0
    for cell in run["cells"]:
        if popcount(cands[cell]) == 1:
            used |= cands[cell]
    for combo in combos:
        required &= combo
    return required & ~used


def find_single_step(cands):
    for index in range(N):
        if popcount(cands[index]) == 1:
            continue
    for run_index, run in enumerate(RUNS):
        required = must_digits(cands, run)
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
                    technique = "Naked pair" if size == 2 else "Naked triple" if size == 3 else "Naked subset"
                    return step_record(
                        technique,
                        explanation,
                        before,
                        cands,
                        list(group) + changed_cells,
                        [run_index],
                    )
                cands[:] = before
        required = must_digits(cands, run)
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
                    technique = "Hidden pair" if size == 2 else "Hidden triple"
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
        required = must_digits(cands, run)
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
        if not (1 <= len(outies) <= 4):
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


def viable_combos(cands, run):
    kept = []
    for combo in combinations(len(run["cells"]), run["sum"]):
        local = [cands[cell] & combo for cell in run["cells"]]
        if not all(local):
            continue
        masks = {0}
        ok = True
        for mask in local:
            nxt = set()
            for used in masks:
                opts = mask & ~used
                while opts:
                    bit = opts & -opts
                    opts -= bit
                    nxt.add(used | bit)
            masks = nxt
            if not masks:
                ok = False
                break
        if ok and combo in masks:
            kept.append(combo)
    return kept


def shares_run(a, b):
    return a != b and bool(set(CELL_RUNS[a]) & set(CELL_RUNS[b]))


def connected_innie_patterns():
    patterns = []
    for direction in ("across", "down"):
        ids = [i for i, run in enumerate(RUNS) if run["dir"] == direction]
        other = "down" if direction == "across" else "across"
        adj = {i: set() for i in ids}
        for run in RUNS:
            if run["dir"] != other:
                continue
            hit = [i for i in ids if set(RUNS[i]["cells"]) & set(run["cells"])]
            for a in hit:
                for b in hit:
                    if a != b:
                        adj[a].add(b)
        seen = set()

        def grow(subset, frontier):
            key = tuple(sorted(subset))
            if key in seen:
                return
            seen.add(key)
            covered_cells = set()
            for run_index in subset:
                covered_cells.update(RUNS[run_index]["cells"])
            contained = []
            filled = set()
            for run_index, run in enumerate(RUNS):
                if run["dir"] != other:
                    continue
                if set(run["cells"]) <= covered_cells:
                    contained.append(run_index)
                    filled.update(run["cells"])
            outies = sorted(cell for cell in covered_cells if cell not in filled)
            if 1 <= len(outies) <= 4:
                patterns.append((sorted(subset), contained, outies))
            if len(subset) >= 6:
                return
            for node in list(frontier):
                for nb in adj[node]:
                    if nb not in subset:
                        grow(subset | {nb}, frontier | {nb})

        for run_index in ids:
            grow({run_index}, {run_index})
    return patterns


UNION_INNIES = connected_innie_patterns()


def apply_outie_sum(cands, cover, contained, outies, label):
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
        raise Contradiction(f"{label} has no digits that make the required sum")
    before = clone(cands)
    changed = []
    for k, cell in enumerate(outies):
        if cands[cell] & ~possible[k]:
            cands[cell] &= possible[k]
            if not cands[cell]:
                raise Contradiction(f"{cell_name(cell)} has no digit left")
            changed.append(cell)
    if not changed:
        cands[:] = before
        return None
    explanation = (
        f"{label}: the covering runs sum to {sum(RUNS[i]['sum'] for i in cover)} and the fully contained "
        f"crossing runs sum to {sum(RUNS[i]['sum'] for i in contained)}. The leftover cells "
        + ", ".join(cell_name(cell) for cell in outies)
        + f" must sum to {target}, which removes candidates from "
        + ", ".join(cell_name(cell) for cell in changed)
        + "."
    )
    return step_record("Sum difference", explanation, before, cands, outies, list(cover) + list(contained))


def find_union_innie_step(cands):
    for cover, contained, outies in UNION_INNIES:
        step = apply_outie_sum(
            cands,
            cover,
            contained,
            outies,
            "Across a union of whole runs",
        )
        if step:
            return step
    return None


def find_cage_step(cands):
    """If an innie sum belongs to one run, drop combinations that miss that subset sum."""
    patterns = []
    for axis, start, end, cover in BANDS:
        covered_cells = set()
        for run_index in cover:
            covered_cells.update(RUNS[run_index]["cells"])
        other = "down" if axis == "row" else "across"
        contained = []
        filled = set()
        for run_index, run in enumerate(RUNS):
            if run["dir"] != other:
                continue
            if all(cell in covered_cells for cell in run["cells"]):
                contained.append(run_index)
                filled.update(run["cells"])
        outies = [cell for cell in covered_cells if cell not in filled]
        if 2 <= len(outies) <= 4:
            patterns.append((cover, contained, outies))
    for cover, contained, outies in UNION_INNIES:
        if 2 <= len(outies) <= 4:
            patterns.append((cover, contained, outies))

    for cover, contained, outies in patterns:
        host = None
        for run_index, run in enumerate(RUNS):
            if set(outies) <= set(run["cells"]) and len(outies) < len(run["cells"]):
                host = run_index
                break
        if host is None:
            continue
        target = sum(RUNS[i]["sum"] for i in cover) - sum(RUNS[i]["sum"] for i in contained)
        run = RUNS[host]
        kept = []
        for combo in viable_combos(cands, run):
            # combinations are digit sets; the subset sum is checked by assignments below
            kept.append(combo)
        support = [0] * len(run["cells"])
        alive = False
        outie_set = set(outies)
        for combo in kept:
            local = [cands[cell] & combo for cell in run["cells"]]
            length = len(run["cells"])
            # enumerate assignments and keep those whose outie cells sum to target
            assignment = [0] * length

            def rec(i, used, subtotal):
                nonlocal alive
                if i == length:
                    if subtotal == target:
                        alive = True
                        for k in range(length):
                            support[k] |= assignment[k]
                    return
                opts = local[i] & ~used
                while opts:
                    bit = opts & -opts
                    opts -= bit
                    assignment[i] = bit
                    add = bit.bit_length() if run["cells"][i] in outie_set else 0
                    rec(i + 1, used | bit, subtotal + add)

            rec(0, 0, 0)
        if not alive:
            raise Contradiction(f"{run_name(host)} has no combination matching the subset sum {target}")
        before = clone(cands)
        changed = []
        for offset, cell in enumerate(run["cells"]):
            if support[offset] and (cands[cell] & ~support[offset]):
                cands[cell] &= support[offset]
                changed.append(cell)
        if changed:
            explanation = (
                f"The cells " + ", ".join(cell_name(cell) for cell in outies)
                + f" sum to {target}, and they all lie in {run_name(host)}. "
                f"Combinations of that run that give those cells any other sum are impossible, which removes candidates from "
                + ", ".join(cell_name(cell) for cell in changed)
                + "."
            )
            return step_record("Cage split", explanation, before, cands, outies + changed, [host] + list(cover) + list(contained))
        cands[:] = before
    return None


def find_fish_step(cands):
    for digit in range(1, 10):
        bit = 1 << (digit - 1)
        for direction in ("across", "down"):
            bases = []
            for run_index, run in enumerate(RUNS):
                if run["dir"] != direction:
                    continue
                if any(cands[cell] == bit for cell in run["cells"]):
                    continue
                required = must_digits(cands, run)
                if not (required & bit):
                    continue
                spots = [cell for cell in run["cells"] if cands[cell] & bit]
                if len(spots) < 2:
                    continue
                covers = set()
                for cell in spots:
                    perp = [other for other in CELL_RUNS[cell] if RUNS[other]["dir"] != direction]
                    if len(perp) != 1:
                        covers = set()
                        break
                    covers.add(perp[0])
                if covers:
                    bases.append((run_index, spots, covers))
            for size, name in ((2, "X-wing"), (3, "Swordfish")):
                if len(bases) < size:
                    continue
                for group in icomb(bases, size):
                    cover = set()
                    spots = []
                    for _run_index, run_spots, run_covers in group:
                        cover |= run_covers
                        spots.extend(run_spots)
                    if len(cover) != size:
                        continue
                    before = clone(cands)
                    changed = []
                    spotset = set(spots)
                    for cover_index in cover:
                        for cell in RUNS[cover_index]["cells"]:
                            if cell in spotset:
                                continue
                            if cands[cell] == bit:
                                raise Contradiction(
                                    f"{digit} is placed at {cell_name(cell)}, outside the {name.lower()} for that digit"
                                )
                            if popcount(cands[cell]) > 1 and (cands[cell] & bit):
                                cands[cell] &= ~bit
                                if not cands[cell]:
                                    raise Contradiction(f"{cell_name(cell)} has no digit left")
                                changed.append(cell)
                    if changed:
                        base_names = ", ".join(run_name(item[0]) for item in group)
                        cover_names = ", ".join(run_name(item) for item in sorted(cover))
                        explanation = (
                            f"{digit} is required in {base_names}. In those runs it can only go where they meet "
                            f"{cover_names}. Each of those crossing runs can hold {digit} only once, so {digit} is removed from "
                            + ", ".join(cell_name(cell) for cell in changed)
                            + "."
                        )
                        return step_record(
                            name,
                            explanation,
                            before,
                            cands,
                            spots + changed,
                            [item[0] for item in group] + sorted(cover),
                        )
                    cands[:] = before
    return None


def run_cannot_avoid(cands, run, digit):
    bit = 1 << (digit - 1)
    if any(cands[cell] == bit for cell in run["cells"]):
        return False
    combos = viable_combos(cands, run)
    if not combos:
        return True
    return all(combo & bit for combo in combos)


def kraken_squeeze(cands, run_a, run_b, cross, digit):
    bit = 1 << (digit - 1)
    if not (run_cannot_avoid(cands, RUNS[run_a], digit) and run_cannot_avoid(cands, RUNS[run_b], digit)):
        return False
    positions = [
        spot
        for run_index in (run_a, run_b)
        for spot in RUNS[run_index]["cells"]
        if cands[spot] & bit
    ]
    # Both runs can no longer avoid the digit, and every place left for it lies in one crossing run.
    return all(spot in RUNS[cross]["cells"] for spot in positions)


def follow_kraken_assumption(cands, run_a, run_b, cross, digit, seed_cell):
    """Follow combinations after one assumption. Return True once the squeeze is visible."""
    squeezed = False

    def note():
        nonlocal squeezed
        if kraken_squeeze(cands, run_a, run_b, cross, digit):
            squeezed = True
        return squeezed

    def touch(cell, dirty):
        dirty.update(CELL_RUNS[cell])

    try:
        if note():
            return True
        dirty = set(CELL_RUNS[seed_cell])
        for _ in range(80):
            if not dirty:
                return note()
            pending = list(dirty)
            dirty.clear()
            for run_index in pending:
                run = RUNS[run_index]
                support = run_support(cands, run)
                for offset, cell in enumerate(run["cells"]):
                    allowed = cands[cell] & support[offset]
                    if not allowed:
                        return note()
                    if popcount(cands[cell]) > 1 and allowed != cands[cell]:
                        cands[cell] = allowed
                        touch(cell, dirty)
                used = 0
                for cell in run["cells"]:
                    if popcount(cands[cell]) == 1:
                        used |= cands[cell]
                for cell in run["cells"]:
                    if popcount(cands[cell]) > 1 and (cands[cell] & used):
                        cands[cell] &= ~used
                        if not cands[cell]:
                            return note()
                        touch(cell, dirty)
            if note():
                return True
        return note()
    except Contradiction:
        return note()


def run_needs_digit(cands, run, digit):
    bit = 1 << (digit - 1)
    if any(cands[cell] == bit for cell in run["cells"]):
        return False
    combos = viable_combos(cands, run)
    return bool(combos) and all(combo & bit for combo in combos)


def escape_open(cands, run, digit):
    bit = 1 << (digit - 1)
    if any(cands[cell] == bit for cell in run["cells"]):
        return False
    combos = viable_combos(cands, run)
    return any(not (combo & bit) for combo in combos)


def kraken_watch(cands, run_a, run_b, other_squares, digit):
    """Candidates that can remove the digit from an outside square, or close an escape."""
    bit = 1 << (digit - 1)
    watch = {}

    def add(cell, trial_digit):
        if popcount(cands[cell]) > 1 and (cands[cell] & (1 << (trial_digit - 1))):
            watch.setdefault(cell, set()).add(trial_digit)

    for cell in other_squares:
        for trial_digit in bits(cands[cell]):
            if trial_digit != digit:
                add(cell, trial_digit)
        for run_index in CELL_RUNS[cell]:
            for peer in RUNS[run_index]["cells"]:
                if peer != cell:
                    add(peer, digit)
    for run_index in (run_a, run_b):
        run = RUNS[run_index]
        escapes = [combo for combo in viable_combos(cands, run) if not (combo & bit)]
        if not escapes:
            continue
        for cell in run["cells"]:
            if popcount(cands[cell]) <= 1:
                continue
            for trial_digit in bits(cands[cell]):
                trial_bit = 1 << (trial_digit - 1)
                if all(not (combo & trial_bit) for combo in escapes):
                    add(cell, trial_digit)
    return watch


def find_kraken_step(cands):
    for digit in range(1, 10):
        bit = 1 << (digit - 1)
        for direction in ("across", "down"):
            info = {}
            for run_index, run in enumerate(RUNS):
                if run["dir"] != direction:
                    continue
                needs = run_needs_digit(cands, run, digit)
                escapes = escape_open(cands, run, digit)
                if not (needs or escapes):
                    continue
                spots = [cell for cell in run["cells"] if cands[cell] & bit]
                if spots:
                    info[run_index] = (needs, escapes, spots)
            by_cross = {}
            for run_index, (_needs, _escapes, spots) in info.items():
                counts = {}
                for cell in spots:
                    perp = [other for other in CELL_RUNS[cell] if RUNS[other]["dir"] != direction]
                    if len(perp) == 1:
                        counts[perp[0]] = counts.get(perp[0], 0) + 1
                if not counts:
                    continue
                cross = max(counts, key=counts.get)
                if counts[cross] >= 1 and counts[cross] * 2 >= len(spots):
                    by_cross.setdefault(cross, []).append(run_index)
            for cross, run_ids in by_cross.items():
                if len(run_ids) < 2:
                    continue
                for run_a, run_b in icomb(run_ids, 2):
                    spots = info[run_a][2] + info[run_b][2]
                    other_squares = [cell for cell in spots if cell not in RUNS[cross]["cells"]]
                    if len(other_squares) > 4:
                        continue
                    if not any(cell in RUNS[cross]["cells"] for cell in info[run_a][2]):
                        continue
                    if not any(cell in RUNS[cross]["cells"] for cell in info[run_b][2]):
                        continue
                    if kraken_squeeze(cands, run_a, run_b, cross, digit):
                        raise Contradiction(
                            f"{digit} would have to go twice in {run_name(cross)}"
                        )
                    # A candidate that can close an escape, or remove the digit from an outside square, is the one that can spring the trap.
                    watch = kraken_watch(cands, run_a, run_b, other_squares, digit)
                    for cell in sorted(watch):
                        for trial_digit in sorted(watch[cell]):
                            trial = clone(cands)
                            trial[cell] = 1 << (trial_digit - 1)
                            if not follow_kraken_assumption(trial, run_a, run_b, cross, digit, cell):
                                continue
                            before = clone(cands)
                            cands[cell] &= ~(1 << (trial_digit - 1))
                            if not cands[cell]:
                                raise Contradiction(f"{cell_name(cell)} has no digit left")
                            escape_note = ""
                            if info[run_a][1] or info[run_b][1]:
                                escape_note = (
                                    f" One of the runs can still avoid {digit} through an escape combination, "
                                    f"and this candidate closes that escape."
                                )
                            positions = [
                                spot
                                for run_index in (run_a, run_b)
                                for spot in RUNS[run_index]["cells"]
                                if trial[spot] & bit
                            ]
                            explanation = (
                                f"{sentence_run(run_a)} and {sentence_run(run_b)} both need {digit}, unless an escape combination avoids it. "
                                f"Most of the remaining places for {digit} lie in {run_name(cross)}, which can hold {digit} only once. "
                                f"If {cell_name(cell)} is {trial_digit}, following the combinations removes {digit} from the other squares of both runs."
                                f"{escape_note} Both runs would then need {digit} in {run_name(cross)}. "
                                f"So {cell_name(cell)} cannot be {trial_digit}."
                            )
                            return step_record(
                                "Kraken sum",
                                explanation,
                                before,
                                cands,
                                [cell] + positions + other_squares,
                                [run_a, run_b, cross],
                            )
    return None


def find_chain_step(cands):
    # X-chain on a required digit.
    for digit in range(1, 10):
        bit = 1 << (digit - 1)
        strong = {}
        for run_index, run in enumerate(RUNS):
            required = must_digits(cands, run)
            spots = [cell for cell in run["cells"] if cands[cell] & bit]
            if (required & bit) and len(spots) == 2:
                a, b = spots
                strong.setdefault(a, set()).add(b)
                strong.setdefault(b, set()).add(a)
        nodes = [cell for cell in range(N) if cands[cell] & bit and popcount(cands[cell]) > 1]
        for start in nodes:
            # start -strong- a -weak- b -strong- end
            for mid1 in strong.get(start, ()):
                for mid2 in nodes:
                    if mid2 in (start, mid1) or not shares_run(mid1, mid2):
                        continue
                    for end in strong.get(mid2, ()):
                        if end in (start, mid1, mid2):
                            continue
                        before = clone(cands)
                        changed = []
                        for cell in nodes:
                            if cell in (start, mid1, mid2, end):
                                continue
                            if shares_run(cell, start) and shares_run(cell, end) and (cands[cell] & bit):
                                cands[cell] &= ~bit
                                if not cands[cell]:
                                    raise Contradiction(f"{cell_name(cell)} has no digit left")
                                changed.append(cell)
                        if changed:
                            explanation = (
                                f"For digit {digit}, {cell_name(start)} and {cell_name(mid1)} are the only places in their run, "
                                f"and {cell_name(mid2)} and {cell_name(end)} are the only places in theirs. "
                                f"One end of that chain is {digit}, so {digit} is removed from "
                                + ", ".join(cell_name(cell) for cell in changed)
                                + ", which see both ends."
                            )
                            return step_record(
                                "X-chain",
                                explanation,
                                before,
                                cands,
                                [start, mid1, mid2, end] + changed,
                                sorted({run for cell in (start, mid1, mid2, end) for run in CELL_RUNS[cell]}),
                            )
                        cands[:] = before

    # XY-chain on bivalue cells.
    bivalue = [cell for cell in range(N) if popcount(cands[cell]) == 2]
    for start in bivalue:
        start_digits = bits(cands[start])
        for first in start_digits:
            other = start_digits[0] if start_digits[1] == first else start_digits[1]
            # walk up to 4 further bivalue cells
            stack = [(start, other, [start])]
            while stack:
                cell, need, path = stack.pop()
                if len(path) >= 5:
                    continue
                for nxt in bivalue:
                    if nxt in path or not shares_run(cell, nxt):
                        continue
                    if not (cands[nxt] & (1 << (need - 1))):
                        continue
                    nxt_digits = bits(cands[nxt])
                    if need not in nxt_digits:
                        continue
                    exit_digit = nxt_digits[0] if nxt_digits[1] == need else nxt_digits[1]
                    new_path = path + [nxt]
                    if exit_digit == first and len(new_path) >= 3:
                        before = clone(cands)
                        changed = []
                        bit = 1 << (first - 1)
                        for victim in range(N):
                            if victim in (start, nxt) or popcount(cands[victim]) <= 1:
                                continue
                            if (cands[victim] & bit) and shares_run(victim, start) and shares_run(victim, nxt):
                                cands[victim] &= ~bit
                                if not cands[victim]:
                                    raise Contradiction(f"{cell_name(victim)} has no digit left")
                                changed.append(victim)
                        if changed:
                            explanation = (
                                "The two-candidate cells "
                                + ", ".join(cell_name(item) for item in new_path)
                                + f" form a chain that starts and ends with {first}. A cell that sees both ends cannot be {first}, so {first} is removed from "
                                + ", ".join(cell_name(item) for item in changed)
                                + "."
                            )
                            return step_record(
                                "XY-chain",
                                explanation,
                                before,
                                cands,
                                new_path + changed,
                                sorted({run for item in new_path for run in CELL_RUNS[item]}),
                            )
                        cands[:] = before
                    elif len(new_path) < 5:
                        stack.append((nxt, exit_digit, new_path))
    longer = find_long_x_chain(cands)
    if longer:
        return longer
    return None


def conjugate_pairs(cands, digit):
    bit = 1 << (digit - 1)
    strong = {}
    for run in RUNS:
        required = must_digits(cands, run)
        spots = [cell for cell in run["cells"] if cands[cell] & bit]
        if (required & bit) and len(spots) == 2:
            a, b = spots
            strong.setdefault(a, set()).add(b)
            strong.setdefault(b, set()).add(a)
    return strong


def find_long_x_chain(cands):
    """X-chain with up to four strong links on one required digit."""
    for digit in range(1, 10):
        bit = 1 << (digit - 1)
        strong = conjugate_pairs(cands, digit)
        nodes = [cell for cell in range(N) if cands[cell] & bit and popcount(cands[cell]) > 1]
        for start in nodes:
            stack = [(start, [start], True)]
            seen = set()
            while stack:
                cell, path, need_strong = stack.pop()
                key = (cell, tuple(path), need_strong)
                if key in seen or len(path) > 8:
                    continue
                seen.add(key)
                if need_strong:
                    for nxt in strong.get(cell, ()):
                        if nxt not in path:
                            stack.append((nxt, path + [nxt], False))
                else:
                    if len(path) >= 4 and len(path) % 2 == 0:
                        end = cell
                        before = clone(cands)
                        changed = []
                        for victim in nodes:
                            if victim in path:
                                continue
                            if shares_run(victim, start) and shares_run(victim, end) and (cands[victim] & bit):
                                cands[victim] &= ~bit
                                if not cands[victim]:
                                    raise Contradiction(f"{cell_name(victim)} has no digit left")
                                changed.append(victim)
                        if changed:
                            explanation = (
                                f"For digit {digit}, the chain "
                                + " – ".join(cell_name(item) for item in path)
                                + f" alternates between the only two places for {digit} in a run and a weaker link inside one run. "
                                f"One end of the chain is {digit}, so {digit} is removed from "
                                + ", ".join(cell_name(item) for item in changed)
                                + ", which see both ends."
                            )
                            return step_record(
                                "X-chain",
                                explanation,
                                before,
                                cands,
                                path + changed,
                                sorted({run for item in path for run in CELL_RUNS[item]}),
                            )
                        cands[:] = before
                    for nxt in nodes:
                        if nxt in path or not shares_run(cell, nxt):
                            continue
                        stack.append((nxt, path + [nxt], True))
    return None


def find_aic_step(cands):
    """Short alternating inference chain on cell candidates."""
    strong = {}
    weak = {}

    def add(graph, a, b):
        graph.setdefault(a, set()).add(b)
        graph.setdefault(b, set()).add(a)

    for cell in range(N):
        digits = bits(cands[cell])
        if len(digits) == 2:
            add(strong, (cell, digits[0]), (cell, digits[1]))
        for left, right in icomb(digits, 2):
            add(weak, (cell, left), (cell, right))
    for digit in range(1, 10):
        bit = 1 << (digit - 1)
        pairs = conjugate_pairs(cands, digit)
        for cell, others in pairs.items():
            for other in others:
                add(strong, (cell, digit), (other, digit))
        for run in RUNS:
            spots = [cell for cell in run["cells"] if cands[cell] & bit and popcount(cands[cell]) > 1]
            for left, right in icomb(spots, 2):
                add(weak, (left, digit), (right, digit))

    nodes = list(strong)
    for start in nodes:
        stack = [(start, [start], True)]
        seen = set()
        while stack:
            node, path, need_strong = stack.pop()
            key = (node, tuple(path), need_strong)
            if key in seen or len(path) > 7:
                continue
            seen.add(key)
            graph = strong if need_strong else weak
            for nxt in graph.get(node, ()):
                if nxt in path:
                    continue
                new_path = path + [nxt]
                if (not need_strong) and len(new_path) >= 4 and len(new_path) % 2 == 1:
                    # path length counts nodes; a chain that starts and ends on a strong link has an odd node count? 
                    # start -strong- a -weak- b -strong- end is 4 nodes and ends after a strong step.
                    pass
                stack.append((nxt, new_path, not need_strong))
            if need_strong or len(path) < 4 or len(path) % 2 == 1:
                continue
            end = node
            if start[1] != end[1] or start[0] == end[0]:
                continue
            digit = start[1]
            bit = 1 << (digit - 1)
            before = clone(cands)
            changed = []
            path_cells = {item[0] for item in path}
            for victim in range(N):
                if victim in path_cells or popcount(cands[victim]) <= 1:
                    continue
                if (cands[victim] & bit) and shares_run(victim, start[0]) and shares_run(victim, end[0]):
                    cands[victim] &= ~bit
                    if not cands[victim]:
                        raise Contradiction(f"{cell_name(victim)} has no digit left")
                    changed.append(victim)
            if changed:
                explanation = (
                    "The candidates "
                    + ", ".join(f"{digit_} in {cell_name(cell)}" for cell, digit_ in path)
                    + f" form an alternating chain. At least one end is {digit}, so a cell that sees both ends cannot be {digit}. "
                    f"{digit} is removed from "
                    + ", ".join(cell_name(cell) for cell in changed)
                    + "."
                )
                return step_record(
                    "AIC",
                    explanation,
                    before,
                    cands,
                    [item[0] for item in path] + changed,
                    sorted({run for item in path for run in CELL_RUNS[item[0]]}),
                )
            cands[:] = before
    return None


def find_medusa_step(cands):
    for run_index, run in enumerate(RUNS):
        combos = viable_combos(cands, run)
        if len(combos) not in (2, 3):
            continue
        survivors = []
        dead = []
        for combo in combos:
            trial = clone(cands)
            broken = None
            for cell in run["cells"]:
                trial[cell] &= combo
                if not trial[cell]:
                    broken = f"{cell_name(cell)} cannot take the digits of that combination"
                    break
            if not broken:
                reason, _length = propagate_silent(trial)
                if reason:
                    broken = reason
            if broken:
                dead.append((combo, broken))
            else:
                survivors.append((combo, trial))
        if not survivors:
            raise Contradiction(f"{run_name(run_index)} has no combination left")
        if not dead and len(survivors) < 2:
            continue
        before = clone(cands)
        changed = []
        for cell in range(N):
            if popcount(cands[cell]) <= 1:
                continue
            # A digit survives if any combination that is still possible still allows it.
            agreed = 0
            for _combo, trial in survivors:
                agreed |= trial[cell]
            if agreed and (cands[cell] & ~agreed):
                cands[cell] &= agreed
                if not cands[cell]:
                    raise Contradiction(f"{cell_name(cell)} has no digit left")
                changed.append(cell)
        if not changed:
            cands[:] = before
            continue
        if dead:
            dead_text = "; ".join(
                f"{combo_text([combo])} fails because {reason}" for combo, reason in dead
            )
            kept = combo_text([combo for combo, _trial in survivors])
            explanation = (
                f"{sentence_run(run_index)} has only {combo_text(combos)} left. "
                f"{dead_text}. The run therefore uses {kept}, which removes candidates from "
                + ", ".join(cell_name(cell) for cell in changed)
                + "."
            )
        else:
            explanation = (
                f"{sentence_run(run_index)} has only {combo_text(combos)} left. "
                f"Whichever of those combinations is used, the same candidates disappear from "
                + ", ".join(cell_name(cell) for cell in changed)
                + "."
            )
        return step_record(
            "Medusa on combinations",
            explanation,
            before,
            cands,
            run["cells"] + changed,
            [run_index],
        )
    return None


def logic_finders(include_medusa=True, include_kraken=True):
    finders = [
        find_combination_step,
        find_single_step,
        find_subset_step,
        find_locked_step,
        find_permutation_step,
        find_innie_step,
        find_union_innie_step,
        find_cage_step,
        find_fish_step,
    ]
    if include_kraken:
        finders.append(find_kraken_step)
    finders.append(find_chain_step)
    finders.append(find_aic_step)
    if include_medusa:
        finders.append(find_medusa_step)
    return finders


def propagate_silent(cands):
    """Apply logical techniques until a fixpoint. Return (contradiction or None, step count)."""
    try:
        guard = 0
        while guard < 4000:
            guard += 1
            progressed = False
            for finder in logic_finders(include_medusa=False, include_kraken=False):
                step = finder(cands)
                if step:
                    progressed = True
                    break
            if not progressed:
                cleaned = find_combination_step(cands)
                if cleaned:
                    progressed = True
            if not progressed:
                return None, guard
        return "logical propagation did not settle", guard
    except Contradiction as err:
        return err.message, guard


def branch_result(cands, index, digit):
    trial = clone(cands)
    trial[index] = 1 << (digit - 1)
    reason, length = propagate_silent(trial)
    return reason, length, trial


def find_forcing_step(cands):
    order = sorted(
        (index for index in range(N) if 2 <= popcount(cands[index]) <= 3),
        key=lambda index: (popcount(cands[index]), index),
    )
    for index in order:
        branches = []
        contradicted = False
        for digit in bits(cands[index]):
            reason, _length, trial = branch_result(cands, index, digit)
            if reason:
                contradicted = True
                break
            branches.append(trial)
        if contradicted or len(branches) < 2:
            continue
        before = clone(cands)
        changed = []
        for cell in range(N):
            if popcount(cands[cell]) <= 1:
                continue
            agreed = 0
            for branch in branches:
                agreed |= branch[cell]
            if agreed and (cands[cell] & ~agreed):
                cands[cell] &= agreed
                if not cands[cell]:
                    raise Contradiction(f"{cell_name(cell)} has no digit left")
                changed.append(cell)
        if changed:
            explanation = (
                f"Every remaining candidate for {cell_name(index)} leads to the same removals in "
                + ", ".join(cell_name(cell) for cell in changed)
                + ". Those candidates can therefore be removed without choosing a branch."
            )
            return step_record(
                "Forcing chain",
                explanation,
                before,
                cands,
                [index] + changed,
                CELL_RUNS[index][:],
            )
        cands[:] = before
    return None


def find_trial_step(cands):
    best = None
    order = sorted(
        (index for index in range(N) if popcount(cands[index]) > 1),
        key=lambda index: (popcount(cands[index]), index),
    )
    for index in order:
        for digit in bits(cands[index]):
            reason, length, _trial = branch_result(cands, index, digit)
            if reason and (best is None or length < best[0]):
                best = (length, index, digit, reason)
    if not best:
        return None
    _length, index, digit, reason = best
    before = clone(cands)
    cands[index] &= ~(1 << (digit - 1))
    if not cands[index]:
        raise Contradiction(f"{cell_name(index)} has no digit left")
    explanation = (
        f"Trial: assume {cell_name(index)} is {digit}. The shortest contradiction found from that assumption "
        f"appears after {_length} logical steps: {reason}. So {cell_name(index)} cannot be {digit}."
    )
    return step_record(
        "Trial (contradiction)",
        explanation,
        before,
        cands,
        [index],
        CELL_RUNS[index][:],
    )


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
            step = find_trial_step(cands)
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
        if len(steps) % 50 == 0 or step["technique"] in ("Forcing chain", "Trial (contradiction)", "Kraken sum", "Medusa on combinations"):
            print(len(steps), step["technique"], flush=True)

    # Final placements must match the known solution.
    for index, (row, col) in enumerate(CELLS):
        if cands[index].bit_length() != SOLUTION[row - 1][col - 1]:
            raise SystemExit(f"final mismatch at R{row}C{col}")

    counts = {}
    for step in steps:
        counts[step["technique"]] = counts.get(step["technique"], 0) + 1
    ordered = [
        "Run combinations",
        "Cross-run intersection",
        "Naked single",
        "Hidden single",
        "Naked pair",
        "Naked triple",
        "Naked subset",
        "Hidden pair",
        "Hidden triple",
        "Locked candidates",
        "Run permutation",
        "Sum difference",
        "Cage split",
        "X-wing",
        "Swordfish",
        "Kraken sum",
        "X-chain",
        "XY-chain",
        "AIC",
        "Medusa on combinations",
        "Forcing chain",
        "Trial (contradiction)",
    ]
    shown = {}
    for name in ordered:
        if counts.get(name, 0) or name in {
            "Naked triple",
            "Hidden pair",
            "Hidden triple",
            "Locked candidates",
            "Cage split",
            "X-wing",
            "Swordfish",
            "Kraken sum",
            "X-chain",
            "XY-chain",
            "AIC",
            "Medusa on combinations",
            "Forcing chain",
            "Trial (contradiction)",
        }:
            shown[name] = counts.get(name, 0)
    for name, count in counts.items():
        if name not in shown:
            shown[name] = count
    counts = shown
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
            "trialSteps": counts.get("Trial (contradiction)", 0),
            "previousTrialSteps": 45,
        },
    }
    out = ROOT / "data/kakuro/walkthrough.json"
    out.write_text(json.dumps(payload, separators=(",", ":")))
    print(json.dumps(payload["summary"], indent=2))
    print("wrote", out, "bytes", out.stat().st_size)


if __name__ == "__main__":
    build()
