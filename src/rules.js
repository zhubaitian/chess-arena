'use strict';
/*
 * 中国象棋规则引擎（无第三方依赖）。
 * 棋盘 9 列 × 10 行：x 0..8 从左到右，y 0..9 从上到下。
 * 上方（y 0..4）为黑方（小写 rnbakcp），下方（y 5..9）为红方（大写 RNBAKCP），红方先行。
 * 棋子: K/k 帅/将  A/a 仕/士  B/b 相/象  N/n 马  R/r 车  C/c 炮  P/p 兵/卒  '.' 空。
 *
 * 规则：马蹩腿、象塞眼且不过河、炮隔子吃、兵/卒过河可横走、士象将不出九宫、
 *      将帅不能照面（白脸将）、被将军必须应将；无合法着法判负（将死/困毙）。
 *      未实现长将/长捉禁例与自然限着；评测/对局侧用三次重复、120 手无吃子、300 手上限判和。
 */

const COLS = 9;
const ROWS = 10;
const INITIAL = [
  'rnbakabnr',
  '.........',
  '.c.....c.',
  'p.p.p.p.p',
  '.........',
  '.........',
  'P.P.P.P.P',
  '.C.....C.',
  '.........',
  'RNBAKABNR',
];
const PIECE_CHARS = new Set('.RNBAKCPrnbakcp'.split(''));
const VALUE = { K: 20000, R: 900, N: 400, C: 450, A: 200, B: 200, P: 100 };
const ORTHO = [[1, 0], [-1, 0], [0, 1], [0, -1]];
const KNIGHT_DELTAS = [[1, 2], [2, 1], [2, -1], [1, -2], [-1, -2], [-2, -1], [-2, 1], [-1, 2]];
const MATE = 100000;
const INF = 1e9;

function initialBoard() {
  return INITIAL.map((r) => r.split(''));
}

function cloneBoard(board) {
  return board.map((r) => r.slice());
}

function isRedPiece(ch) {
  return ch >= 'A' && ch <= 'Z';
}

function applyMove(board, fx, fy, tx, ty) {
  const nb = cloneBoard(board);
  nb[ty][tx] = nb[fy][fx];
  nb[fy][fx] = '.';
  return nb;
}

function pieceMoves(board, x, y) {
  const ch = board[y][x];
  if (ch === '.') return [];
  const t = ch.toUpperCase();
  const red = isRedPiece(ch);
  const out = [];
  const add = (nx, ny) => {
    if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS) return;
    const dst = board[ny][nx];
    if (dst === '.' || isRedPiece(dst) !== red) out.push([nx, ny]);
  };

  if (t === 'K') {
    for (const [dx, dy] of ORTHO) {
      const nx = x + dx;
      const ny = y + dy;
      if (nx >= 3 && nx <= 5 && (red ? ny >= 7 && ny <= 9 : ny >= 0 && ny <= 2)) add(nx, ny);
    }
    // 飞将：同列无阻挡时可吃对方将/帅
    const step = red ? -1 : 1;
    let ny = y + step;
    while (ny >= 0 && ny < ROWS) {
      if (board[ny][x] !== '.') {
        if (board[ny][x].toUpperCase() === 'K' && isRedPiece(board[ny][x]) !== red) out.push([x, ny]);
        break;
      }
      ny += step;
    }
  } else if (t === 'A') {
    for (const [dx, dy] of [[1, 1], [1, -1], [-1, 1], [-1, -1]]) {
      const nx = x + dx;
      const ny = y + dy;
      if (nx >= 3 && nx <= 5 && (red ? ny >= 7 && ny <= 9 : ny >= 0 && ny <= 2)) add(nx, ny);
    }
  } else if (t === 'B') {
    for (const [dx, dy] of [[2, 2], [2, -2], [-2, 2], [-2, -2]]) {
      const nx = x + dx;
      const ny = y + dy;
      if (red && ny < 5) continue;
      if (!red && ny > 4) continue;
      if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS) continue;
      if (board[y + dy / 2][x + dx / 2] !== '.') continue; // 塞象眼
      add(nx, ny);
    }
  } else if (t === 'N') {
    for (const [dx, dy] of KNIGHT_DELTAS) {
      const nx = x + dx;
      const ny = y + dy;
      if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS) continue;
      const lx = Math.abs(dx) === 2 ? x + dx / 2 : x;
      const ly = Math.abs(dy) === 2 ? y + dy / 2 : y;
      if (board[ly][lx] !== '.') continue; // 蹩马腿
      add(nx, ny);
    }
  } else if (t === 'R') {
    for (const [dx, dy] of ORTHO) {
      let nx = x + dx;
      let ny = y + dy;
      while (nx >= 0 && nx < COLS && ny >= 0 && ny < ROWS) {
        const dst = board[ny][nx];
        if (dst === '.') {
          out.push([nx, ny]);
        } else {
          if (isRedPiece(dst) !== red) out.push([nx, ny]);
          break;
        }
        nx += dx;
        ny += dy;
      }
    }
  } else if (t === 'C') {
    for (const [dx, dy] of ORTHO) {
      let nx = x + dx;
      let ny = y + dy;
      let jumped = false;
      while (nx >= 0 && nx < COLS && ny >= 0 && ny < ROWS) {
        const dst = board[ny][nx];
        if (!jumped) {
          if (dst === '.') {
            out.push([nx, ny]);
          } else {
            jumped = true;
          }
        } else if (dst !== '.') {
          if (isRedPiece(dst) !== red) out.push([nx, ny]);
          break;
        }
        nx += dx;
        ny += dy;
      }
    }
  } else if (t === 'P') {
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

/** (x, y) 是否被 byRed 方攻击（用于将/帅受攻判定）。 */
function squareAttacked(board, x, y, byRed) {
  // 车 / 将帅照面
  for (const [dx, dy] of ORTHO) {
    let nx = x + dx;
    let ny = y + dy;
    while (nx >= 0 && nx < COLS && ny >= 0 && ny < ROWS) {
      const ch = board[ny][nx];
      if (ch !== '.') {
        if (isRedPiece(ch) === byRed) {
          const t = ch.toUpperCase();
          if (t === 'R') return true;
          if (t === 'K' && dx === 0) return true;
        }
        break;
      }
      nx += dx;
      ny += dy;
    }
  }
  // 炮
  for (const [dx, dy] of ORTHO) {
    let nx = x + dx;
    let ny = y + dy;
    let screen = false;
    while (nx >= 0 && nx < COLS && ny >= 0 && ny < ROWS) {
      const ch = board[ny][nx];
      if (ch !== '.') {
        if (!screen) {
          screen = true;
        } else {
          if (isRedPiece(ch) === byRed && ch.toUpperCase() === 'C') return true;
          break;
        }
      }
      nx += dx;
      ny += dy;
    }
  }
  // 马
  for (const [dx, dy] of KNIGHT_DELTAS) {
    const nx = x + dx;
    const ny = y + dy;
    if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS) continue;
    const ch = board[ny][nx];
    if (ch !== '.' && isRedPiece(ch) === byRed && ch.toUpperCase() === 'N') {
      const ddx = x - nx;
      const ddy = y - ny;
      const lx = Math.abs(ddx) === 2 ? nx + ddx / 2 : nx;
      const ly = Math.abs(ddy) === 2 ? ny + ddy / 2 : ny;
      if (board[ly][lx] === '.') return true;
    }
  }
  // 兵 / 卒
  if (byRed) {
    if (y + 1 < ROWS && board[y + 1][x] === 'P') return true;
    if (y <= 4) {
      if (x - 1 >= 0 && board[y][x - 1] === 'P') return true;
      if (x + 1 < COLS && board[y][x + 1] === 'P') return true;
    }
  } else {
    if (y - 1 >= 0 && board[y - 1][x] === 'p') return true;
    if (y >= 5) {
      if (x - 1 >= 0 && board[y][x - 1] === 'p') return true;
      if (x + 1 < COLS && board[y][x + 1] === 'p') return true;
    }
  }
  return false;
}

function findKing(board, red) {
  const target = red ? 'K' : 'k';
  for (let y = 0; y < ROWS; y++) {
    for (let x = 0; x < COLS; x++) {
      if (board[y][x] === target) return [x, y];
    }
  }
  return null;
}

function inCheck(board, side) {
  const red = side === 'r';
  const kp = findKing(board, red);
  if (!kp) return true;
  return squareAttacked(board, kp[0], kp[1], !red);
}

/** 返回所有合法着法 [[fx, fy, tx, ty], ...]。 */
function legalMoves(board, side) {
  const red = side === 'r';
  const out = [];
  for (let y = 0; y < ROWS; y++) {
    for (let x = 0; x < COLS; x++) {
      const ch = board[y][x];
      if (ch === '.' || isRedPiece(ch) !== red) continue;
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
  for (const row of board) for (const ch of row) if (ch !== '.') n++;
  return n;
}

module.exports = {
  COLS,
  ROWS,
  INITIAL,
  PIECE_CHARS,
  VALUE,
  MATE,
  INF,
  initialBoard,
  cloneBoard,
  isRedPiece,
  applyMove,
  pieceMoves,
  squareAttacked,
  findKing,
  inCheck,
  legalMoves,
  countPieces,
};
