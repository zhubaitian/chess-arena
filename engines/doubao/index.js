const COLS = 9;
const ROWS = 10;
const INITIAL = [
  "rnbakabnr",
  ".........",
  ".c.....c.",
  "p.p.p.p.p",
  ".........",
  ".........",
  "P.P.P.P.P",
  ".C.....C.",
  ".........",
  "RNBAKABNR",
];
const PIECE_CHARS = new Set(".RNBAKCPrnbakcp".split(""));
const VALUE = { K: 20000, R: 900, N: 400, C: 450, A: 200, B: 200, P: 100 };
const ORTHO = [
  [1, 0],
  [-1, 0],
  [0, 1],
  [0, -1],
];
const KNIGHT_DELTAS = [
  [1, 2],
  [2, 1],
  [2, -1],
  [1, -2],
  [-1, -2],
  [-2, -1],
  [-2, 1],
  [-1, 2],
];
const MATE = 100000;
const INF = 1e9;

const PST = {
  P: [
    [60, 50, 40, 30, 20, 20, 30, 40, 50],
    [50, 40, 30, 20, 10, 10, 20, 30, 40],
    [40, 30, 20, 10, 0, 0, 10, 20, 30],
    [30, 20, 10, 0, 0, 0, 0, 10, 20],
    [20, 10, 0, 0, 0, 0, 0, 0, 10],
    [10, 0, 0, 0, 0, 0, 0, 0, 0],
    [5, 0, 0, 0, 0, 0, 0, 0, 5],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
  ],
  R: [
    [10, 10, 10, 12, 14, 12, 10, 10, 10],
    [12, 14, 14, 16, 18, 16, 14, 14, 12],
    [10, 10, 12, 14, 16, 14, 12, 10, 10],
    [8, 8, 10, 12, 14, 12, 10, 8, 8],
    [6, 6, 8, 10, 12, 10, 8, 6, 6],
    [6, 6, 8, 10, 12, 10, 8, 6, 6],
    [8, 8, 10, 12, 14, 12, 10, 8, 8],
    [10, 10, 12, 14, 16, 14, 12, 10, 10],
    [12, 14, 14, 16, 18, 16, 14, 14, 12],
    [10, 10, 10, 12, 14, 12, 10, 10, 10],
  ],
  C: [
    [6, 4, 2, 0, 0, 0, 2, 4, 6],
    [8, 6, 4, 2, 2, 2, 4, 6, 8],
    [6, 4, 2, 0, 0, 0, 2, 4, 6],
    [4, 2, 0, -2, -2, -2, 0, 2, 4],
    [2, 0, -2, -4, -4, -4, -2, 0, 2],
    [2, 0, -2, -4, -4, -4, -2, 0, 2],
    [4, 2, 0, -2, -2, -2, 0, 2, 4],
    [6, 4, 2, 0, 0, 0, 2, 4, 6],
    [8, 6, 4, 2, 2, 2, 4, 6, 8],
    [6, 4, 2, 0, 0, 0, 2, 4, 6],
  ],
  N: [
    [4, 8, 12, 16, 16, 16, 12, 8, 4],
    [8, 12, 16, 20, 20, 20, 16, 12, 8],
    [12, 16, 20, 24, 24, 24, 20, 16, 12],
    [10, 14, 18, 22, 22, 22, 18, 14, 10],
    [8, 12, 16, 20, 20, 20, 16, 12, 8],
    [8, 12, 16, 20, 20, 20, 16, 12, 8],
    [10, 14, 18, 22, 22, 22, 18, 14, 10],
    [12, 16, 20, 24, 24, 24, 20, 16, 12],
    [8, 12, 16, 20, 20, 20, 16, 12, 8],
    [4, 8, 12, 16, 16, 16, 12, 8, 4],
  ],
  A: [
    [0, 0, 0, 2, 4, 2, 0, 0, 0],
    [0, 0, 0, 4, 6, 4, 0, 0, 0],
    [0, 0, 0, 2, 4, 2, 0, 0, 0],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 2, 4, 2, 0, 0, 0],
    [0, 0, 0, 4, 6, 4, 0, 0, 0],
    [0, 0, 0, 2, 4, 2, 0, 0, 0],
  ],
  B: [
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 2, 0, 4, 0, 2, 0, 0],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [2, 0, 0, 0, 2, 0, 0, 0, 2],
    [2, 0, 0, 0, 2, 0, 0, 0, 2],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 2, 0, 4, 0, 2, 0, 0],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
  ],
  K: [
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 2, 4, 2, 0, 0, 0],
    [0, 0, 0, 4, 8, 4, 0, 0, 0],
    [0, 0, 0, 2, 4, 2, 0, 0, 0],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 2, 4, 2, 0, 0, 0],
    [0, 0, 0, 4, 8, 4, 0, 0, 0],
    [0, 0, 0, 2, 4, 2, 0, 0, 0],
  ],
};

function initialBoard() {
  return INITIAL.map((r) => r.split(""));
}

function cloneBoard(board) {
  return board.map((r) => r.slice());
}

function isRedPiece(ch) {
  return ch >= "A" && ch <= "Z";
}

function applyMove(board, fx, fy, tx, ty) {
  const nb = cloneBoard(board);
  nb[ty][tx] = nb[fy][fx];
  nb[fy][fx] = ".";
  return nb;
}

function pieceMoves(board, x, y) {
  const ch = board[y][x];
  if (ch === ".") return [];
  const t = ch.toUpperCase();
  const red = isRedPiece(ch);
  const out = [];
  const add = (nx, ny) => {
    if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS) return;
    const dst = board[ny][nx];
    if (dst === "." || isRedPiece(dst) !== red) out.push([nx, ny]);
  };

  if (t === "K") {
    for (const [dx, dy] of ORTHO) {
      const nx = x + dx;
      const ny = y + dy;
      if (nx >= 3 && nx <= 5 && (red ? ny >= 7 && ny <= 9 : ny >= 0 && ny <= 2))
        add(nx, ny);
    }
    const step = red ? -1 : 1;
    let ny = y + step;
    while (ny >= 0 && ny < ROWS) {
      if (board[ny][x] !== ".") {
        if (
          board[ny][x].toUpperCase() === "K" &&
          isRedPiece(board[ny][x]) !== red
        )
          out.push([x, ny]);
        break;
      }
      ny += step;
    }
  } else if (t === "A") {
    for (const [dx, dy] of [
      [1, 1],
      [1, -1],
      [-1, 1],
      [-1, -1],
    ]) {
      const nx = x + dx;
      const ny = y + dy;
      if (nx >= 3 && nx <= 5 && (red ? ny >= 7 && ny <= 9 : ny >= 0 && ny <= 2))
        add(nx, ny);
    }
  } else if (t === "B") {
    for (const [dx, dy] of [
      [2, 2],
      [2, -2],
      [-2, 2],
      [-2, -2],
    ]) {
      const nx = x + dx;
      const ny = y + dy;
      if (red && ny < 5) continue;
      if (!red && ny > 4) continue;
      if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS) continue;
      if (board[y + dy / 2][x + dx / 2] !== ".") continue;
      add(nx, ny);
    }
  } else if (t === "N") {
    for (const [dx, dy] of KNIGHT_DELTAS) {
      const nx = x + dx;
      const ny = y + dy;
      if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS) continue;
      const lx = Math.abs(dx) === 2 ? x + dx / 2 : x;
      const ly = Math.abs(dy) === 2 ? y + dy / 2 : y;
      if (board[ly][lx] !== ".") continue;
      add(nx, ny);
    }
  } else if (t === "R") {
    for (const [dx, dy] of ORTHO) {
      let nx = x + dx;
      let ny = y + dy;
      while (nx >= 0 && nx < COLS && ny >= 0 && ny < ROWS) {
        const dst = board[ny][nx];
        if (dst === ".") {
          out.push([nx, ny]);
        } else {
          if (isRedPiece(dst) !== red) out.push([nx, ny]);
          break;
        }
        nx += dx;
        ny += dy;
      }
    }
  } else if (t === "C") {
    for (const [dx, dy] of ORTHO) {
      let nx = x + dx;
      let ny = y + dy;
      let jumped = false;
      while (nx >= 0 && nx < COLS && ny >= 0 && ny < ROWS) {
        const dst = board[ny][nx];
        if (!jumped) {
          if (dst === ".") {
            out.push([nx, ny]);
          } else {
            jumped = true;
          }
        } else if (dst !== ".") {
          if (isRedPiece(dst) !== red) out.push([nx, ny]);
          break;
        }
        nx += dx;
        ny += dy;
      }
    }
  } else if (t === "P") {
    const step = red ? -1 : 1;
    add(x, y + step);
    const crossed = red ? y <= 4 : y >= 5;
    if (crossed) {
      add(x - 1, y);
      add(x + 1, y);
    }
  }
  return out;
}

function squareAttacked(board, x, y, byRed) {
  for (const [dx, dy] of ORTHO) {
    let nx = x + dx;
    let ny = y + dy;
    while (nx >= 0 && nx < COLS && ny >= 0 && ny < ROWS) {
      const ch = board[ny][nx];
      if (ch !== ".") {
        if (isRedPiece(ch) === byRed) {
          const t = ch.toUpperCase();
          if (t === "R") return true;
          if (t === "K" && dx === 0) return true;
        }
        break;
      }
      nx += dx;
      ny += dy;
    }
  }

  for (const [dx, dy] of ORTHO) {
    let nx = x + dx;
    let ny = y + dy;
    let screen = false;
    while (nx >= 0 && nx < COLS && ny >= 0 && ny < ROWS) {
      const ch = board[ny][nx];
      if (ch !== ".") {
        if (!screen) {
          screen = true;
        } else {
          if (isRedPiece(ch) === byRed && ch.toUpperCase() === "C") return true;
          break;
        }
      }
      nx += dx;
      ny += dy;
    }
  }

  for (const [dx, dy] of KNIGHT_DELTAS) {
    const nx = x + dx;
    const ny = y + dy;
    if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS) continue;
    const ch = board[ny][nx];
    if (ch !== "." && isRedPiece(ch) === byRed && ch.toUpperCase() === "N") {
      const ddx = x - nx;
      const ddy = y - ny;
      const lx = Math.abs(ddx) === 2 ? nx + ddx / 2 : nx;
      const ly = Math.abs(ddy) === 2 ? ny + ddy / 2 : ny;
      if (board[ly][lx] === ".") return true;
    }
  }

  if (byRed) {
    if (y + 1 < ROWS && board[y + 1][x] === "P") return true;
    if (y <= 4) {
      if (x - 1 >= 0 && board[y][x - 1] === "P") return true;
      if (x + 1 < COLS && board[y][x + 1] === "P") return true;
    }
  } else {
    if (y - 1 >= 0 && board[y - 1][x] === "p") return true;
    if (y >= 5) {
      if (x - 1 >= 0 && board[y][x - 1] === "p") return true;
      if (x + 1 < COLS && board[y][x + 1] === "p") return true;
    }
  }
  return false;
}

function findKing(board, red) {
  const target = red ? "K" : "k";
  for (let y = 0; y < ROWS; y++) {
    for (let x = 0; x < COLS; x++) {
      if (board[y][x] === target) return [x, y];
    }
  }
  return null;
}

function inCheck(board, side) {
  const red = side === "r";
  const kp = findKing(board, red);
  if (!kp) return true;
  return squareAttacked(board, kp[0], kp[1], !red);
}

function legalMoves(board, side) {
  const red = side === "r";
  const out = [];
  for (let y = 0; y < ROWS; y++) {
    for (let x = 0; x < COLS; x++) {
      const ch = board[y][x];
      if (ch === "." || isRedPiece(ch) !== red) continue;
      for (const [tx, ty] of pieceMoves(board, x, y)) {
        const nb = applyMove(board, x, y, tx, ty);
        if (!inCheck(nb, side)) out.push([x, y, tx, ty]);
      }
    }
  }
  return out;
}

function countPieces(board) {
  let n = 0;
  for (const row of board) for (const ch of row) if (ch !== ".") n++;
  return n;
}

let deadline = 0;
let nodes = 0;
let history = null;
let killers = null;
const TIMEOUT = Symbol("timeout");

function checkTime() {
  if ((nodes++ & 2047) === 0 && Date.now() > deadline) throw TIMEOUT;
}

function sameMove(a, b) {
  return (
    a && b && a[0] === b[0] && a[1] === b[1] && a[2] === b[2] && a[3] === b[3]
  );
}

function makeMove(board, m) {
  const [fx, fy, tx, ty] = m;
  const captured = board[ty][tx];
  board[ty][tx] = board[fy][fx];
  board[fy][fx] = ".";
  return captured;
}

function unmakeMove(board, m, captured) {
  const [fx, fy, tx, ty] = m;
  board[fy][fx] = board[ty][tx];
  board[ty][tx] = captured;
}

function generateLegalMoves(board, side) {
  const red = side === "r";
  const moves = [];
  for (let y = 0; y < ROWS; y++) {
    for (let x = 0; x < COLS; x++) {
      const ch = board[y][x];
      if (ch === "." || isRedPiece(ch) !== red) continue;
      const pseudo = pieceMoves(board, x, y);
      for (const [tx, ty] of pseudo) {
        const captured = board[ty][tx];
        board[ty][tx] = ch;
        board[y][x] = ".";
        if (!inCheck(board, side)) moves.push([x, y, tx, ty]);
        board[y][x] = ch;
        board[ty][tx] = captured;
      }
    }
  }
  return moves;
}

function moveScore(board, m, ply) {
  const [fx, fy, tx, ty] = m;
  const ch = board[fy][fx];
  const captured = board[ty][tx];
  if (captured !== ".") {
    return (
      100000 + 10 * VALUE[captured.toUpperCase()] - VALUE[ch.toUpperCase()]
    );
  }
  if (killers[ply]) {
    if (sameMove(m, killers[ply][0])) return 90000;
    if (sameMove(m, killers[ply][1])) return 80000;
  }
  const idx = (fy * 9 + fx) * 81 + (ty * 9 + tx);
  return history[idx] || 0;
}

function orderMoves(board, moves, ply) {
  moves.sort((a, b) => moveScore(board, b, ply) - moveScore(board, a, ply));
}

function evaluate(board) {
  let score = 0;
  for (let y = 0; y < ROWS; y++) {
    for (let x = 0; x < COLS; x++) {
      const ch = board[y][x];
      if (ch === ".") continue;
      const red = isRedPiece(ch);
      const t = ch.toUpperCase();
      const value = VALUE[t] || 0;
      score += red ? value : -value;
      const table = PST[t];
      if (table) {
        const yy = red ? y : ROWS - 1 - y;
        score += red ? table[yy][x] : -table[yy][x];
      }
    }
  }
  return score;
}

function evaluateRelative(board, side) {
  const score = evaluate(board);
  return side === "r" ? score : -score;
}

function qsearch(board, side, alpha, beta, ply, qd) {
  checkTime();
  const checked = inCheck(board, side);
  if (qd >= 6) return evaluateRelative(board, side);

  if (!checked) {
    const standPat = evaluateRelative(board, side);
    if (standPat >= beta) return beta;
    if (standPat > alpha) alpha = standPat;
  }

  const moves = generateLegalMoves(board, side);
  if (moves.length === 0) return -MATE + ply;

  const candidates = checked
    ? moves
    : moves.filter((m) => board[m[3]][m[2]] !== ".");
  orderMoves(board, candidates, ply);

  for (const m of candidates) {
    const captured = makeMove(board, m);
    const score = -qsearch(
      board,
      side === "r" ? "b" : "r",
      -beta,
      -alpha,
      ply + 1,
      qd + 1,
    );
    unmakeMove(board, m, captured);
    if (score >= beta) return beta;
    if (score > alpha) alpha = score;
  }
  return alpha;
}

function search(board, side, depth, alpha, beta, ply) {
  checkTime();
  const moves = generateLegalMoves(board, side);
  if (moves.length === 0) return -MATE + ply;
  if (depth <= 0) return qsearch(board, side, alpha, beta, ply, 0);

  orderMoves(board, moves, ply);
  let best = -INF;

  for (const m of moves) {
    const captured = makeMove(board, m);
    const score = -search(
      board,
      side === "r" ? "b" : "r",
      depth - 1,
      -beta,
      -alpha,
      ply + 1,
    );
    unmakeMove(board, m, captured);

    if (score > best) best = score;
    if (score > alpha) alpha = score;

    if (alpha >= beta) {
      if (captured === ".") {
        const idx = (m[1] * 9 + m[0]) * 81 + (m[3] * 9 + m[2]);
        history[idx] = Math.min(1000000, (history[idx] || 0) + depth * depth);
        if (killers[ply] && !sameMove(m, killers[ply][0])) {
          killers[ply][1] = killers[ply][0];
          killers[ply][0] = m;
        }
      }
      break;
    }
  }
  return best;
}

function chooseMove(board, side, timeMs) {
  let best = null;
  try {
    const moves = generateLegalMoves(board, side);
    if (moves.length === 0) return null;
    if (moves.length === 1) return moves[0];

    const budget = Math.max(1, Math.floor((Number(timeMs) || 0) * 0.75));
    deadline = Date.now() + budget;
    nodes = 0;
    history = new Int32Array(81 * 81);
    killers = Array.from({ length: 64 }, () => [null, null]);

    orderMoves(board, moves, 0);
    best = moves[0];
    let bestScore = -INF;

    for (let depth = 1; depth <= 8; depth++) {
      if (Date.now() > deadline) break;

      if (best) {
        const idx = moves.findIndex((m) => sameMove(m, best));
        if (idx > 0) {
          const [pv] = moves.splice(idx, 1);
          moves.unshift(pv);
        }
      }

      let alpha = -INF;
      const beta = INF;
      let currentBest = null;
      let currentScore = -INF;

      for (const m of moves) {
        if (Date.now() > deadline) throw TIMEOUT;
        const captured = makeMove(board, m);
        const score = -search(
          board,
          side === "r" ? "b" : "r",
          depth - 1,
          -beta,
          -alpha,
          1,
        );
        unmakeMove(board, m, captured);

        if (score > currentScore) {
          currentScore = score;
          currentBest = m;
        }
        if (score > alpha) alpha = score;
      }

      if (currentBest) {
        best = currentBest;
        bestScore = currentScore;
      }

      if (Math.abs(bestScore) > MATE - 100) break;
      if (Date.now() > deadline) break;
    }

    return best;
  } catch (err) {
    if (err === TIMEOUT && best) return best;
    throw err;
  }
}

module.exports = { chooseMove, legalMoves, initialBoard, inCheck };
