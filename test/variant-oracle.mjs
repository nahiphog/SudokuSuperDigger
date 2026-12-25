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

const poleSolutionText =
  "148573296732869145659241738213496857467158329985732461576314982321985674894627513";
const polePuzzleText =
  "...5.........69......2...3.......8.7...1.8...9.5.......7...4......98.........7...";
const poleSolution = stringToPuzzle(poleSolutionText);
const polePuzzle = stringToPuzzle(polePuzzleText);
if (!solutionFits("pole", polePuzzle, poleSolution)) {
  throw new Error("example Pole Position solution does not fit the puzzle and rule");
}
const pole = verifyVariant("pole", polePuzzle);
console.log("pole example", pole.clues, pole.solutions, pole.ok, pole.solution ? [...pole.solution].join("") : null);
if (pole.clues !== 16) throw new Error("Pole Position sample should have 16 clues");
if (!pole.ok || pole.solutions !== 1) throw new Error("Pole Position sample should be unique");
if ([...pole.solution].join("") !== poleSolutionText) {
  throw new Error("Pole Position sample solution does not match the expected grid");
}

const poleBroken = poleSolution.slice();
poleBroken[0] = 2;
if (solutionFits("pole", polePuzzle, poleBroken)) {
  throw new Error("a grid that breaks the Pole Position rule must be rejected");
}

const poleEmpty = verifyVariant("pole", empty);
console.log("pole empty solutions capped", poleEmpty.solutions, "complete", poleEmpty.complete);
if (poleEmpty.solutions < 2 || !poleEmpty.complete) {
  throw new Error("empty Pole Position board should have multiple solutions");
}

const sumsSolutionText =
  "135789246784236951296514837519847362623951784847362195372695418951478623468123579";
const sumsPuzzleText =
  "......2..7.4.3.....9.5.4...5.98.....6.3...7.4.....21.5...6.5.1.....7.6.3..8......";
const sumsSolution = stringToPuzzle(sumsSolutionText);
const sumsPuzzle = stringToPuzzle(sumsPuzzleText);
if (!solutionFits("sums", sumsPuzzle, sumsSolution)) {
  throw new Error("example Symmetric Sums solution does not fit the puzzle and rule");
}
const sums = verifyVariant("sums", sumsPuzzle);
console.log("sums example", sums.clues, sums.solutions, sums.ok, sums.solution ? [...sums.solution].join("") : null);
if (sums.clues !== 24) throw new Error("Symmetric Sums sample should have 24 clues");
if (!sums.ok || sums.solutions !== 1) throw new Error("Symmetric Sums sample should be unique");
if ([...sums.solution].join("") !== sumsSolutionText) {
  throw new Error("Symmetric Sums sample solution does not match the expected grid");
}

const sumsBroken = sumsSolution.slice();
sumsBroken[40] = 4;
if (solutionFits("sums", sumsPuzzle, sumsBroken)) {
  throw new Error("a grid that breaks the Symmetric Sums rule must be rejected");
}

const sumsEmpty = verifyVariant("sums", empty);
console.log("sums empty solutions capped", sumsEmpty.solutions, "complete", sumsEmpty.complete);
if (sumsEmpty.solutions < 2 || !sumsEmpty.complete) {
  throw new Error("empty Symmetric Sums board should have multiple solutions");
}

const touchySolutionText =
  "439125768268734159157869243712958634896347512345612897523481976671293485984576321";
const touchyPuzzleText =
  ".39....6.......1............1...8.3...........4.6...9............1.......8....32.";
const touchySolution = stringToPuzzle(touchySolutionText);
const touchyPuzzle = stringToPuzzle(touchyPuzzleText);
if (!solutionFits("touchy", touchyPuzzle, touchySolution)) {
  throw new Error("example Touchy solution does not fit the puzzle and rule");
}
const touchy = verifyVariant("touchy", touchyPuzzle);
console.log("touchy example", touchy.clues, touchy.solutions, touchy.ok, touchy.solution ? [...touchy.solution].join("") : null);
if (touchy.clues !== 14) throw new Error("Touchy sample should have 14 clues");
if (!touchy.ok || touchy.solutions !== 1) throw new Error("Touchy sample should be unique");
if ([...touchy.solution].join("") !== touchySolutionText) {
  throw new Error("Touchy sample solution does not match the expected grid");
}

const touchyBroken = touchySolution.slice();
touchyBroken[0] = 1;
if (solutionFits("touchy", touchyPuzzle, touchyBroken)) {
  throw new Error("a grid that breaks the Touchy rule must be rejected");
}

const touchyEmpty = verifyVariant("touchy", empty);
console.log("touchy empty solutions capped", touchyEmpty.solutions, "complete", touchyEmpty.complete);
if (touchyEmpty.solutions < 2 || !touchyEmpty.complete) {
  throw new Error("empty Touchy board should have multiple solutions");
}

const quadroSolutionText =
  "847932561251468739396751284983214675125673498764589123419327856632845917578196342";
const quadroPuzzleText =
  "847..2..........39..6......9.....6...2...3.........1.......7......8.5.......9....";
const quadroSolution = stringToPuzzle(quadroSolutionText);
const quadroPuzzle = stringToPuzzle(quadroPuzzleText);
if (!solutionFits("quadro", quadroPuzzle, quadroSolution)) {
  throw new Error("example Quadro solution does not fit the puzzle and rule");
}
const quadro = verifyVariant("quadro", quadroPuzzle);
console.log("quadro example", quadro.clues, quadro.solutions, quadro.ok, quadro.solution ? [...quadro.solution].join("") : null);
if (quadro.clues !== 16) throw new Error("Quadro sample should have 16 clues");
if (!quadro.ok || quadro.solutions !== 1) throw new Error("Quadro sample should be unique");
if ([...quadro.solution].join("") !== quadroSolutionText) {
  throw new Error("Quadro sample solution does not match the expected grid");
}

const quadroBroken = quadroSolution.slice();
quadroBroken[3] = 8;
if (solutionFits("quadro", quadroPuzzle, quadroBroken)) {
  throw new Error("a grid that breaks the Quadro rule must be rejected");
}

const quadroEmpty = verifyVariant("quadro", empty);
console.log("quadro empty solutions capped", quadroEmpty.solutions, "complete", quadroEmpty.complete);
if (quadroEmpty.solutions < 2 || !quadroEmpty.complete) {
  throw new Error("empty Quadro board should have multiple solutions");
}

const extraVariants = [
  "one-of-each",
  "double-diagonal",
  "hashtag",
  "anti-king",
  "anti-knight",
  "anti-king-and-anti-knight",
  "anti-knight-or-anti-king",
  "entropy",
  "anti-battenburg",
  "windoku",
  "anti-windoku",
  "non-consecutive",
  "disjoint-groups",
];
const engineSrc = await import("node:fs").then((fs) =>
  fs.readFileSync(new URL("../js/rating/simulation-worker.js", import.meta.url), "utf8")
);
const engine = globalThis;
engine.postMessage = () => {};
(0, eval)(engineSrc + "\n;globalThis.__solve = be;");
const emptyGrid = Array.from({ length: 9 }, () => Array(9).fill(0));

for (const variant of extraVariants) {
  const extraEmpty = verifyVariant(variant, empty);
  const engineEmpty = engine.__solve(emptyGrid, variant, 2, false);
  console.log(variant, "empty", extraEmpty.solutions, "engine", engineEmpty.count);
  if (extraEmpty.solutions !== engineEmpty.count || !extraEmpty.complete) {
    throw new Error(variant + " empty-board count does not match the rating engine");
  }
  const filled = engine.__solve(emptyGrid, variant, 1, true).solution.flat();
  const filledPuzzle = Uint8Array.from(filled);
  if (!solutionFits(variant, filledPuzzle, filledPuzzle)) {
    throw new Error(variant + " engine solution does not fit the rule");
  }
  const partial = filledPuzzle.slice();
  for (let i = 0; i < 81; i += 3) partial[i] = 0;
  const ours = verifyVariant(variant, partial);
  const board = Array.from({ length: 9 }, (_, r) => Array.from(partial.slice(r * 9, r * 9 + 9)));
  const enginePartial = engine.__solve(board, variant, 2, false);
  if (ours.solutions !== enginePartial.count) {
    throw new Error(variant + " partial count does not match the rating engine");
  }
}

console.log("variant oracle passed");
