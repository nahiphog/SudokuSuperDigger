import fs from "node:fs";

const html = fs.readFileSync(new URL("../index.html", import.meta.url), "utf8");
const expected = [
  "classic",
  "classic-16",
  "diagonal",
  "anti",
  "one-of-each",
  "double-diagonal",
  "hashtag",
  "queen",
  "anti-king",
  "anti-knight",
  "anti-king-and-anti-knight",
  "anti-knight-or-anti-king",
  "entropy",
  "quadro",
  "anti-battenburg",
  "windoku",
  "anti-windoku",
  "gattai",
  "gattai-rectangle",
  "extended",
  "disjoint-grids",
  "sums",
  "pole",
  "non-consecutive",
  "disjoint-groups",
  "dutch",
  "touchy",
  "either-or",
  "pencilmark-2",
  "pencilmark-3",
  "intersection_sum",
  "intersection_product",
  "intersection_pencilmark",
  "sandwich",
  "edge-difference",
  "skyscraper",
  "x-sums",
  "sum-before-nine",
];

if (html.includes("data-variant=")) throw new Error("variant buttons should be replaced by the dropdown");
if (!html.includes('id="variant-select"')) throw new Error("variant dropdown is missing");
if (!html.includes('for="variant-select"')) throw new Error("variant dropdown label is missing");
if (!html.includes('id="about-button"')) throw new Error("about button is missing");
if (!html.includes('id="about-dialog"')) throw new Error("about dialog is missing");
if (!html.includes('id="rules-toggle"')) throw new Error("rules toggle is missing");
if (!html.includes('id="rules" hidden')) throw new Error("variant rules should start hidden");
const header = html.slice(html.indexOf('<header class="top">'), html.indexOf("</header>"));
if (header.includes('class="lede"') || header.includes("Search for a classic Sudoku")) {
  throw new Error("intro paragraph should not stay in the header");
}

const groups = [...html.matchAll(/<optgroup label="([^"]+)">/g)].map((match) => match[1]);
const expectedGroups = [
  "Classic / Size",
  "Diagonals",
  "Chess &amp; Adjacency",
  "2×2 subgrids",
  "Regions &amp; Overlapping",
  "Miscellaneous",
  "Intersection",
  "Edges",
];
if (groups.join("|") !== expectedGroups.join("|")) {
  throw new Error("variant groups mismatch: " + groups.join(", "));
}

const values = [...html.matchAll(/<option value="([^"]+)"/g)].map((match) => match[1]);
if (values.length !== 38) throw new Error("expected 38 variants, got " + values.length);
if (new Set(values).size !== values.length) throw new Error("duplicate variant options");
if (values.join("|") !== expected.join("|")) throw new Error("variant list mismatch: " + values.join(", "));

console.log("variant menu ok", values.length, "variants in", groups.length, "groups");
