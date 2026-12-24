import { stringToPuzzle, verifyVariant, solutionFits } from "../js/variant.js";

const antiSolution = stringToPuzzle(
  "293716485564829137781435629926173548457968312318542976145687293839251764672394851"
);
const antiPuzzle = stringToPuzzle(
  "...7.........29....8.......9......48.5.....1.31......6.......9....25.........4..."
);
if (!solutionFits("anti", antiPuzzle, antiSolution)) {
  throw new Error("example anti solution does not fit the puzzle and rule");
}
const anti = verifyVariant("anti", antiPuzzle);
console.log("anti example", anti.clues, anti.solutions, anti.ok);
if (!anti.ok || anti.solutions !== 1) throw new Error("anti example should be unique");

// A classic-unique puzzle is not automatically unique under the anti rule,
// and the checker must finish rather than stop at a budget.
const empty = new Uint8Array(81);
const many = verifyVariant("anti", empty);
console.log("anti empty solutions capped", many.solutions, "complete", many.complete);
if (many.solutions < 2 || !many.complete) throw new Error("empty anti board should have multiple solutions");

const diagEmpty = verifyVariant("diagonal", empty);
console.log("diag empty solutions capped", diagEmpty.solutions, "complete", diagEmpty.complete);
if (diagEmpty.solutions < 2 || !diagEmpty.complete) throw new Error("empty diagonal board should have multiple solutions");

console.log("variant oracle passed");
