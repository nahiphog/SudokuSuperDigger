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

const queenSolution = stringToPuzzle(
  "753892614984136572216457893321945768695728431478613925162574389537289146849361257"
);
const queenPuzzle = stringToPuzzle(
  "...........41.65....6..78..3...4.76.6..7.8..1.78.1...5..25..3....72.91..........."
);
if (!solutionFits("queen", queenPuzzle, queenSolution)) {
  throw new Error("example queen solution does not fit the puzzle and diagonal rule");
}
const queen = verifyVariant("queen", queenPuzzle);
console.log("queen example", queen.clues, queen.solutions, queen.ok);
if (!queen.ok || queen.solutions !== 1) throw new Error("queen example should be unique");

const queenEmpty = verifyVariant("queen", empty);
console.log("queen empty solutions capped", queenEmpty.solutions, "complete", queenEmpty.complete);
if (queenEmpty.solutions < 2 || !queenEmpty.complete) throw new Error("empty queen board should have multiple solutions");

const dutchSolution = stringToPuzzle(
  "413978562856412973279365814342189756761523498985746231698251347134897625527634189"
);
const dutchPuzzle = stringToPuzzle(
  "..39.........1....2..3..8...4...9....61...49....7...3...8..1..7....9.........41.."
);
if (!solutionFits("dutch", dutchPuzzle, dutchSolution)) {
  throw new Error("example Dutch flatmates solution does not fit the puzzle and rule");
}
const dutch = verifyVariant("dutch", dutchPuzzle);
console.log("dutch example", dutch.clues, dutch.solutions, dutch.ok);
if (dutch.clues !== 20) throw new Error("Dutch flatmates sample should have 20 clues");
if (!dutch.ok || dutch.solutions !== 1) throw new Error("Dutch flatmates sample should be unique");

const broken = dutchSolution.slice();
broken[6] = 4;
if (solutionFits("dutch", dutchPuzzle, broken)) {
  throw new Error("a grid that breaks the Dutch flatmates rule must be rejected");
}

const dutchEmpty = verifyVariant("dutch", empty);
console.log("dutch empty solutions capped", dutchEmpty.solutions, "complete", dutchEmpty.complete);
if (dutchEmpty.solutions < 2 || !dutchEmpty.complete) {
  throw new Error("empty Dutch flatmates board should have multiple solutions");
}

console.log("variant oracle passed");
