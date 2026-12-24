const DIAG = new Set([0, 10, 20, 30, 40, 50, 60, 70, 80, 8, 16, 24, 32, 40, 48, 56, 64, 72]);

export function renderPuzzleGrid(gridEl, puzzle, marked) {
  gridEl.replaceChildren();
  for (let i = 0; i < 81; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    if (marked && DIAG.has(i)) cell.classList.add("marked");
    if (puzzle[i]) {
      cell.textContent = String(puzzle[i]);
      cell.classList.add("given");
    }
    gridEl.appendChild(cell);
  }
}

export function renderSolutionGrid(gridEl, puzzle, solution, marked) {
  gridEl.replaceChildren();
  for (let i = 0; i < 81; i++) {
    const cell = document.createElement("div");
    cell.className = "cell";
    cell.setAttribute("role", "gridcell");
    if (marked && DIAG.has(i)) cell.classList.add("marked");
    cell.textContent = String(solution[i]);
    cell.classList.add(puzzle[i] ? "given" : "filled");
    gridEl.appendChild(cell);
  }
}

function drawGrid(ctx, puzzle, solution, marked, originX, originY, size) {
  const cell = size / 9;
  ctx.fillStyle = "#ffffff";
  ctx.fillRect(originX, originY, size, size);
  ctx.strokeStyle = "#1d1914";
  ctx.lineWidth = 3;
  ctx.strokeRect(originX + 1.5, originY + 1.5, size - 3, size - 3);

  for (let i = 0; i < 81; i++) {
    const r = (i / 9) | 0;
    const c = i % 9;
    const x = originX + c * cell;
    const y = originY + r * cell;
    if (marked && DIAG.has(i)) {
      ctx.fillStyle = "#f7f1e4";
      ctx.fillRect(x, y, cell, cell);
    }
    ctx.strokeStyle = c % 3 === 2 && c !== 8 ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = c % 3 === 2 && c !== 8 ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x + cell, y);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();
    ctx.strokeStyle = r % 3 === 2 && r !== 8 ? "#1d1914" : "#e4dccf";
    ctx.lineWidth = r % 3 === 2 && r !== 8 ? 2.5 : 1;
    ctx.beginPath();
    ctx.moveTo(x, y + cell);
    ctx.lineTo(x + cell, y + cell);
    ctx.stroke();

    const given = puzzle[i];
    const digit = solution ? solution[i] : given;
    if (!digit) continue;
    ctx.fillStyle = solution && !given ? "#1d4ed8" : "#1d1914";
    ctx.font = `${solution && !given ? 500 : 700} ${Math.round(cell * 0.52)}px "Avenir Next", "Segoe UI", sans-serif`;
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText(String(digit), x + cell / 2, y + cell / 2 + 1);
  }
}

export function gridPngBlob(puzzle, solution, marked) {
  const size = 540;
  const pad = 24;
  const canvas = document.createElement("canvas");
  canvas.width = size + pad * 2;
  canvas.height = size + pad * 2;
  const ctx = canvas.getContext("2d");
  ctx.fillStyle = "#fffdf8";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  drawGrid(ctx, puzzle, solution || null, marked, pad, pad, size);
  return new Promise((resolve, reject) => {
    canvas.toBlob((blob) => {
      if (blob) resolve(blob);
      else reject(new Error("Could not render the grid image"));
    }, "image/png");
  });
}

function downloadBlob(blob, filename) {
  const url = URL.createObjectURL(blob);
  const link = document.createElement("a");
  link.href = url;
  link.download = filename;
  document.body.appendChild(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

export async function copyText(text) {
  await navigator.clipboard.writeText(text);
}

export async function copyGridImage(puzzle, solution, marked, filename) {
  const blobPromise = gridPngBlob(puzzle, solution, marked);
  const canWriteImage =
    typeof ClipboardItem === "function" &&
    navigator.clipboard &&
    typeof navigator.clipboard.write === "function";
  if (canWriteImage) {
    try {
      // Pass a promise so the clipboard write stays inside the click gesture.
      await navigator.clipboard.write([new ClipboardItem({ "image/png": blobPromise })]);
      return { copied: true, downloaded: false };
    } catch {
      // Fall through to a download when the browser refuses image clipboard writes.
    }
  }
  downloadBlob(await blobPromise, filename);
  return { copied: false, downloaded: true };
}

export function flashButton(button, label) {
  const original = button.dataset.label || button.textContent;
  button.dataset.label = original;
  button.textContent = label;
  setTimeout(() => {
    button.textContent = button.dataset.label;
  }, 1400);
}
