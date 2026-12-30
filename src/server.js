#!/usr/bin/env node
'use strict';
/*
 * 象棋本地棋盘 UI 服务（Node.js，无第三方依赖，仅监听 127.0.0.1）。
 *   GET  /                      棋盘页面（public/index.html）
 *   GET  /api/xiangqi/engines   可选引擎列表：engines/<name>/ + Pikafish 10 级
 *   GET  /api/xiangqi/init      初始局面
 *   POST /api/xiangqi/move      走一步棋（校验合法性）
 *   POST /api/xiangqi/ai        让指定引擎走一步
 *
 * 用法: node src/server.js [--port 8770] [--no-open]
 */
const http = require('http');
const fs = require('fs');
const path = require('path');
const { exec } = require('child_process');
const rules = require('./rules');
const pk = require('./pikafish');
const { EngineProcess, resolveEngine } = require('./engine-process');

const ROOT = path.resolve(__dirname, '..');
const ENGINES_DIR = path.join(ROOT, 'engines');
const HTML_PATH = path.join(ROOT, 'public', 'index.html');
const LEVEL_LABELS = { easy: '简单', normal: '普通', hard: '较难' };
const PF_TIMEOUT_MS = 30000;

let pfOpts = {};

// ---------- 引擎列表 ----------
function listEngines() {
  const out = [];
  if (fs.existsSync(ENGINES_DIR)) {
    const names = fs.readdirSync(ENGINES_DIR).sort();
    for (const name of names) {
      if (name.startsWith('_') || name.startsWith('.')) continue;
      const dir = path.join(ENGINES_DIR, name);
      if (!fs.statSync(dir).isDirectory() || !resolveEngine(dir)) continue;
      let meta = {};
      try { meta = JSON.parse(fs.readFileSync(path.join(dir, 'engine.json'), 'utf8')); } catch (e) { meta = {}; }
      out.push({
        id: name,
        model: meta.model || name,
        description: meta.description || '',
        options: [{ value: 'default', label: '' }],
      });
    }
  }
  if (pk.available(pfOpts)) {
    out.push({
      id: 'pikafish',
      model: 'Pikafish 擂主',
      description: '现成 NNUE 象棋引擎，按搜索量/深度分 10 级',
      options: pk.TIERS.map((t) => ({
        value: `${t.mode}:${t.value}`,
        label: `${t.name} (${t.mode} ${t.value})`,
      })),
    });
  }
  return out;
}

// ---------- Pikafish 单例（串行访问） ----------
let pf = null;
let pfChain = Promise.resolve();

function withPikafish(fn) {
  const run = async () => {
    if (!pf) {
      pf = new pk.Pikafish(pfOpts);
      await pf.start();
    }
    try {
      return await fn(pf);
    } catch (e) {
      try { pf.close(); } catch (e2) { /* ignore */ }
      pf = null;
      throw e;
    }
  };
  const p = pfChain.then(run, run);
  pfChain = p.catch(() => {});
  return p;
}

// ---------- 模型引擎子进程 ----------
const engineProcs = new Map();

function getEngineProc(engineId) {
  if (!/^[A-Za-z0-9._-]+$/.test(engineId)) throw new Error('非法 engine: ' + engineId);
  const dir = path.join(ENGINES_DIR, engineId);
  const info = resolveEngine(dir);
  if (!info) throw new Error('找不到算法引擎（需要 engine.c / engine.cpp）: ' + engineId);
  let proc = engineProcs.get(engineId);
  if (!proc) {
    proc = new EngineProcess(info.file);
    engineProcs.set(engineId, proc);
  }
  return proc;
}

// 每次测评开始前清空模型引擎进程（置换表等状态）并重置 Pikafish，保证重复测评起跑状态一致
async function resetEngines() {
  for (const [, proc] of engineProcs) {
    try { proc.close(); } catch (e) { /* ignore */ }
  }
  engineProcs.clear();
  if (pf) {
    try {
      await withPikafish((p) => p.newGame());
    } catch (e) {
      try { pf.close(); } catch (e2) { /* ignore */ }
      pf = null;
    }
  }
}

// ---------- 局面校验 / payload ----------
function validateBoard(board) {
  if (!Array.isArray(board) || board.length !== rules.ROWS) throw new Error('棋盘必须是 10 行');
  const out = [];
  let nk = 0;
  let nK = 0;
  for (let i = 0; i < board.length; i++) {
    const row = board[i];
    if (typeof row !== 'string' || row.length !== rules.COLS) throw new Error(`第 ${i} 行必须是长度 9 的字符串`);
    for (const ch of row) {
      if (!rules.PIECE_CHARS.has(ch)) throw new Error('非法棋子字符: ' + JSON.stringify(ch));
    }
    nk += row.split('k').length - 1;
    nK += row.split('K').length - 1;
    out.push(row.split(''));
  }
  if (nK !== 1 || nk !== 1) throw new Error('双方必须各有且仅有一个将/帅');
  return out;
}

function validateSide(side) {
  if (side !== 'r' && side !== 'b') throw new Error('side 必须是 r 或 b');
  return side;
}

function nextSide(side) {
  return side === 'r' ? 'b' : 'r';
}

function makePayload(board, side, extra) {
  const moves = rules.legalMoves(board, side);
  const check = rules.inCheck(board, side);
  const over = moves.length === 0;
  let winner = null;
  let reason = '';
  if (over) {
    winner = side === 'r' ? 'b' : 'r';
    const how = check ? '被将死' : '无子可动（困毙）';
    reason = (side === 'r' ? '红方' : '黑方') + how + '，' + (winner === 'b' ? '黑方胜' : '红方胜');
  }
  return Object.assign({
    ok: true,
    board: board.map((r) => r.join('')),
    side,
    legal: moves,
    check,
    over,
    winner,
    reason,
  }, extra || {});
}

// ---------- 接口实现 ----------
function doMove(p) {
  const board = validateBoard(p.board);
  const side = validateSide(p.side);
  const fr = p.from;
  const to = p.to;
  if (!Array.isArray(fr) || !Array.isArray(to)) throw new Error('from / to 格式错误');
  const mv = [Number(fr[0]), Number(fr[1]), Number(to[0]), Number(to[1])];
  if (mv.some((v) => !Number.isInteger(v))) throw new Error('from / to 格式错误');
  const legal = new Set(rules.legalMoves(board, side).map((m) => m.join(',')));
  if (!legal.has(mv.join(','))) throw new Error('非法着法');
  const nb = rules.applyMove(board, mv[0], mv[1], mv[2], mv[3]);
  return makePayload(nb, nextSide(side), { move: mv, ms: 0 });
}

async function doAi(p) {
  const board = validateBoard(p.board);
  const side = validateSide(p.side);
  const engineId = p.engine;
  if (!engineId || typeof engineId !== 'string') throw new Error('缺少 engine');
  let timeMs = Number(p.time_ms);
  if (!Number.isFinite(timeMs)) timeMs = 1000;
  timeMs = Math.max(50, Math.min(10000, Math.round(timeMs)));

  let mv;
  let ms;
  if (engineId === 'pikafish') {
    const lv = String(p.level || 'depth:1');
    let depth = null;
    let nodes = null;
    if (lv.includes(':')) {
      const [mode, valStr] = lv.split(':', 2);
      const val = Number(valStr);
      if (!Number.isInteger(val) || val < 1) throw new Error('非法 Pikafish 档位: ' + lv);
      if (mode === 'depth') depth = val;
      else if (mode === 'nodes') nodes = val;
      else throw new Error('Pikafish 档位模式错误: ' + mode);
    } else {
      const val = Number(lv);
      if (!Number.isInteger(val) || val < 1) throw new Error('Pikafish 档位格式错误: ' + lv);
      depth = val;
    }
    const t0 = Date.now();
    mv = await withPikafish((pf) => pf.bestMove(board, side, { depth, nodes, timeoutMs: PF_TIMEOUT_MS }));
    ms = Date.now() - t0;
  } else {
    const proc = getEngineProc(engineId);
    let resp;
    try {
      resp = await proc.move(board, side, timeMs, timeMs + 2000);
    } catch (e) {
      if (e.code === 'ETIMEDOUT') throw new Error(`引擎超时（> ${timeMs + 2000} ms）`);
      throw new Error('引擎异常: ' + e.message);
    }
    if (!resp.ok) throw new Error('引擎报错: ' + resp.error);
    if (resp.move === null || resp.move === undefined) throw new Error('引擎返回 null（存在合法着法）');
    mv = resp.move;
    ms = resp.ms;
  }
  if (!Array.isArray(mv) || mv.length !== 4 || mv.some((v) => !Number.isInteger(v))) {
    throw new Error('引擎返回格式错误的着法: ' + JSON.stringify(mv));
  }
  const legal = new Set(rules.legalMoves(board, side).map((m) => m.join(',')));
  if (!legal.has(mv.join(','))) throw new Error('引擎返回非法着法: ' + JSON.stringify(mv));
  const nb = rules.applyMove(board, mv[0], mv[1], mv[2], mv[3]);
  return makePayload(nb, nextSide(side), { move: mv, ms: Math.round(Number(ms) * 10) / 10 });
}

// ---------- HTTP 服务 ----------
function sendJson(res, code, obj) {
  const body = Buffer.from(JSON.stringify(obj), 'utf8');
  res.writeHead(code, {
    'Content-Type': 'application/json; charset=utf-8',
    'Content-Length': body.length,
    'Cache-Control': 'no-store',
  });
  res.end(body);
}

function readJson(req) {
  return new Promise((resolve, reject) => {
    let size = 0;
    const chunks = [];
    req.on('data', (c) => {
      size += c.length;
      if (size > 2 * 1024 * 1024) { reject(new Error('请求体过大')); req.destroy(); return; }
      chunks.push(c);
    });
    req.on('end', () => {
      try { resolve(JSON.parse(Buffer.concat(chunks).toString('utf8') || '{}')); }
      catch (e) { reject(new Error('JSON 解析失败')); }
    });
    req.on('error', reject);
  });
}

function createServer() {
  return http.createServer(async (req, res) => {
    try {
      const url = new URL(req.url, 'http://127.0.0.1');
      const p = url.pathname;
      if (req.method === 'GET' && (p === '/' || p === '/index.html')) {
        const html = fs.readFileSync(HTML_PATH);
        res.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8', 'Content-Length': html.length, 'Cache-Control': 'no-store' });
        res.end(html);
        return;
      }
      if (req.method === 'GET' && p === '/api/xiangqi/init') {
        sendJson(res, 200, makePayload(rules.initialBoard(), 'r'));
        return;
      }
      if (req.method === 'GET' && p === '/api/xiangqi/engines') {
        sendJson(res, 200, { ok: true, engines: listEngines() });
        return;
      }
      if (req.method === 'POST' && p === '/api/xiangqi/reset') {
        await resetEngines();
        sendJson(res, 200, { ok: true });
        return;
      }
      if (req.method === 'POST' && (p === '/api/xiangqi/move' || p === '/api/xiangqi/ai')) {
        let payload;
        try {
          payload = await readJson(req);
        } catch (e) {
          sendJson(res, 400, { ok: false, error: e.message });
          return;
        }
        try {
          const out = p === '/api/xiangqi/move' ? doMove(payload) : await doAi(payload);
          sendJson(res, 200, out);
        } catch (e) {
          sendJson(res, 400, { ok: false, error: e.message });
        }
        return;
      }
      sendJson(res, 404, { ok: false, error: 'not found' });
    } catch (e) {
      sendJson(res, 500, { ok: false, error: e.message });
    }
  });
}

function main() {
  const argv = process.argv.slice(2);
  let port = 8770;
  let open = true;
  for (let i = 0; i < argv.length; i++) {
    if (argv[i] === '--port') port = Number(argv[++i]);
    else if (argv[i] === '--no-open') open = false;
    else if (argv[i] === '--pikafish') pfOpts.bin = argv[++i];
    else if (argv[i] === '--nnue') pfOpts.nnue = argv[++i];
    else if (argv[i] === '--help' || argv[i] === '-h') {
      console.log('用法: node src/server.js [--port 8770] [--no-open] [--pikafish <bin>] [--nnue <nnue>]');
      return;
    }
  }
  if (!fs.existsSync(HTML_PATH)) {
    console.error('[失败] 缺少页面文件: ' + HTML_PATH);
    process.exit(1);
  }
  const server = createServer();
  server.on('error', (e) => {
    console.error(`[失败] 无法监听 127.0.0.1:${port}（${e.message}）。可换端口: --port ${port + 1}`);
    process.exit(1);
  });
  server.listen(port, '127.0.0.1', () => {
    const url = `http://127.0.0.1:${port}/`;
    console.log('象棋 UI 已启动: ' + url + '  （按 Ctrl+C 退出）');
    // 预热 Pikafish
    if (pk.available(pfOpts)) {
      withPikafish(async () => {}).catch(() => {});
    }
    if (open && process.platform === 'darwin') {
      exec('open ' + JSON.stringify(url), () => {});
    }
  });
  process.on('SIGINT', () => {
    if (pf) { try { pf.close(); } catch (e) { /* ignore */ } }
    for (const [, proc] of engineProcs) proc.close();
    process.exit(0);
  });
}

if (require.main === module) main();

module.exports = { listEngines, makePayload, doMove, doAi, validateBoard };
