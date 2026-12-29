'use strict';
/*
 * Pikafish 擂主 UCI 封装（Node.js）。
 *
 * 10 级分档（从弱到强）：
 *   1~4 级用 go nodes N 限制搜索量（比 depth 1 更弱）；5~10 级用 go depth N
 *   每级 2 局（被测引擎红黑各一），得分率 > 0.5 算打败该级，得 1 分。
 *
 * 坐标约定与 src/rules.js 一致：
 *   FEN 行序与棋盘一致（黑方首行在上，红方末行在下）
 *   UCI 着法: 文件 a-i = x 0..8；rank 0..9 = y 9..0（rank = 9 - y）
 *   例: "h2e2" -> [7, 7, 4, 7]（炮二平五）
 */
const { spawn } = require('child_process');
const fs = require('fs');
const path = require('path');

const ROOT = path.resolve(__dirname, '..');            // xiangqi-arena/

const TIERS = [
  { name: '入门', mode: 'nodes', value: 1 },
  { name: '新手', mode: 'nodes', value: 3 },
  { name: '学徒', mode: 'nodes', value: 8 },
  { name: '见习', mode: 'nodes', value: 20 },
  { name: '小白', mode: 'depth', value: 1 },
  { name: '初级', mode: 'depth', value: 2 },
  { name: '中级', mode: 'depth', value: 3 },
  { name: '高级', mode: 'depth', value: 6 },
  { name: '大师', mode: 'depth', value: 10 },
  { name: '特级', mode: 'depth', value: 16 },
];

function firstExisting(list) {
  return list.find((p) => p && fs.existsSync(p)) || null;
}

function resolvePaths(opts = {}) {
  const bin = firstExisting([
    opts.bin,
    process.env.PIKAFISH_BIN,
    path.join(ROOT, 'pikafish', 'pikafish'),
    path.join(ROOT, 'pikafish', 'src', 'src', 'pikafish'),
    path.join(ROOT, 'pikafish', 'src', 'pikafish'),
  ]);
  const nnue = firstExisting([
    opts.nnue,
    process.env.PIKAFISH_NNUE,
    path.join(ROOT, 'pikafish', 'pikafish.nnue'),
    path.join(ROOT, 'pikafish', 'src', 'src', 'pikafish.nnue'),
  ]);
  return { bin, nnue };
}

function available(opts) {
  const { bin, nnue } = resolvePaths(opts);
  return Boolean(bin && nnue);
}

function boardToFen(board, side) {
  const ranks = [];
  for (const row of board) {
    let s = '';
    let empty = 0;
    for (const ch of row) {
      if (ch === '.') {
        empty++;
      } else {
        if (empty) { s += String(empty); empty = 0; }
        s += ch;
      }
    }
    if (empty) s += String(empty);
    ranks.push(s);
  }
  return ranks.join('/') + (side === 'r' ? ' w' : ' b') + ' - - 0 1';
}

function uciToMove(uci) {
  const u = String(uci).trim();
  if (u.length < 4 || !/[a-i]/.test(u[0]) || !/[0-9]/.test(u[1]) || !/[a-i]/.test(u[2]) || !/[0-9]/.test(u[3])) {
    throw new Error('无法解析 UCI 着法: ' + uci);
  }
  return [u.charCodeAt(0) - 97, 9 - Number(u[1]), u.charCodeAt(2) - 97, 9 - Number(u[3])];
}

function moveToUci(mv) {
  const [fx, fy, tx, ty] = mv;
  return String.fromCharCode(97 + fx) + (9 - fy) + String.fromCharCode(97 + tx) + (9 - ty);
}

class Pikafish {
  constructor(opts = {}) {
    const { bin, nnue } = resolvePaths(opts);
    this.bin = bin;
    this.nnue = nnue;
    this.threads = opts.threads || 1;
    this.hashMb = opts.hashMb || 32;
    this.proc = null;
    this.buf = '';
    this.waiters = [];
  }

  _onLine(line) {
    for (let i = 0; i < this.waiters.length; i++) {
      const w = this.waiters[i];
      if (w.collect) w.collect.push(line);
      if (w.predicate(line)) {
        this.waiters.splice(i, 1);
        clearTimeout(w.timer);
        w.resolve(w.collect || [line]);
        return;
      }
    }
  }

  _failWaiters(err) {
    const ws = this.waiters;
    this.waiters = [];
    for (const w of ws) {
      clearTimeout(w.timer);
      w.reject(err);
    }
  }

  _wait(predicate, timeoutMs, collect) {
    return new Promise((resolve, reject) => {
      const w = { predicate, resolve, reject, collect: collect || null, timer: null };
      w.timer = setTimeout(() => {
        const idx = this.waiters.indexOf(w);
        if (idx >= 0) this.waiters.splice(idx, 1);
        reject(new Error('Pikafish 等待响应超时'));
      }, timeoutMs);
      this.waiters.push(w);
    });
  }

  _send(cmd) {
    if (!this.proc || this.proc.killed) throw new Error('Pikafish 进程未运行');
    this.proc.stdin.write(cmd + '\n');
  }

  async start() {
    if (!this.bin) throw new Error('找不到 Pikafish 可执行文件（可用 PIKAFISH_BIN 环境变量指定）');
    if (!this.nnue) throw new Error('找不到 NNUE 权重文件（可用 PIKAFISH_NNUE 环境变量指定）');
    this.close();
    this.buf = '';
    this.proc = spawn(this.bin, [], {
      cwd: path.dirname(this.nnue),
      stdio: ['pipe', 'pipe', 'ignore'],
    });
    this.proc.stdout.on('data', (chunk) => {
      this.buf += chunk.toString('utf8');
      let i;
      while ((i = this.buf.indexOf('\n')) >= 0) {
        const line = this.buf.slice(0, i).trim();
        this.buf = this.buf.slice(i + 1);
        this._onLine(line);
      }
    });
    this.proc.on('exit', () => {
      this.proc = null;
      this._failWaiters(new Error('Pikafish 进程已退出'));
    });
    this._send('uci');
    await this._wait((l) => l === 'uciok', 15000);
    this._send('setoption name Threads value ' + this.threads);
    this._send('setoption name Hash value ' + this.hashMb);
    this._send('setoption name EvalFile value ' + this.nnue);
    this._send('isready');
    const lines = await this._wait((l) => l === 'readyok', 30000, []);
    for (const line of lines) {
      const low = line.toLowerCase();
      if (low.includes('error') || low.includes('not found') || low.includes('invalid') || low.includes('failed')) {
        throw new Error('Pikafish 初始化报错: ' + line);
      }
    }
  }

  async newGame() {
    if (!this.proc) { await this.start(); return; }
    this._send('ucinewgame');
    this._send('isready');
    await this._wait((l) => l === 'readyok', 10000);
  }

  /** 按 go depth N 或 go nodes N 求最佳着法，返回 [fx, fy, tx, ty] 或 null。 */
  async bestMove(board, side, { depth = null, nodes = null, timeoutMs = 30000 } = {}) {
    if (!this.proc) await this.start();
    let go = 'go';
    if (depth !== null && depth !== undefined) go += ' depth ' + Number(depth);
    if (nodes !== null && nodes !== undefined) go += ' nodes ' + Number(nodes);
    if (go === 'go') throw new Error('depth 与 nodes 不能同时为空');
    this._send('position fen ' + boardToFen(board, side));
    this._send(go);
    let lines;
    try {
      lines = await this._wait((l) => l.startsWith('bestmove'), timeoutMs);
    } catch (e) {
      this.close();
      throw e;
    }
    const parts = lines[lines.length - 1].split(/\s+/);
    if (parts.length < 2 || parts[1] === '(none)') return null;
    return uciToMove(parts[1]);
  }

  close() {
    if (this.proc) {
      try { this._send('quit'); } catch (e) { /* ignore */ }
      try { this.proc.kill(); } catch (e) { /* ignore */ }
    }
    this.proc = null;
    this._failWaiters(new Error('Pikafish 已关闭'));
  }
}

module.exports = {
  TIERS,
  Pikafish,
  available,
  resolvePaths,
  boardToFen,
  uciToMove,
  moveToUci,
};
