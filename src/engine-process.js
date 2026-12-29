'use strict';
/*
 * C/C++ 引擎子进程管理（带自动编译 + 单步超时保护）。
 *
 * 引擎入口（engines/<name>/ 下，按顺序查找）：
 *   engine.c                          C 引擎（clang 编译）
 *   engine.cpp / engine.cc            C++ 引擎（clang++ 编译）
 *
 * 编译自动完成，无需手动编译：
 *   engine.c / engine.cpp  + 项目通信壳 src/c-worker.c  + 规则库 src/rules_c.c
 *   → engines/<name>/engine.bin（源码或 harness 更新时自动重编）
 * 编译失败 → 抛错（评测里算门槛不通过 0 分）。
 *
 * C/C++ 引擎只需要实现 src/engine_api.h 里的 choose_move()。
 */
const { spawn, spawnSync } = require('child_process');
const fs = require('fs');
const path = require('path');

const C_WORKER = path.join(__dirname, 'c-worker.c');
const RULES_C = path.join(__dirname, 'rules_c.c');

/** 解析引擎入口：返回 { dir, kind: 'c'|'cpp', file } 或 null。 */
function resolveEngine(enginePath) {
  const p = path.resolve(enginePath);
  if (!fs.existsSync(p)) return null;
  if (fs.statSync(p).isFile()) {
    const base = path.basename(p);
    if (base === 'engine.c') return { dir: path.dirname(p), kind: 'c', file: p };
    if (base === 'engine.cpp' || base === 'engine.cc') return { dir: path.dirname(p), kind: 'cpp', file: p };
    return null;
  }
  const c = path.join(p, 'engine.c');
  if (fs.existsSync(c)) return { dir: p, kind: 'c', file: c };
  for (const name of ['engine.cpp', 'engine.cc']) {
    const f = path.join(p, name);
    if (fs.existsSync(f)) return { dir: p, kind: 'cpp', file: f };
  }
  return null;
}

/** 自动编译 C/C++ 引擎（带缓存）。返回 engine.bin 路径。 */
function compileC(info) {
  const bin = path.join(info.dir, 'engine.bin');
  const deps = [info.file, C_WORKER, RULES_C, path.join(__dirname, 'engine_api.h'), path.join(__dirname, 'rules_c.h')];
  let newest = 0;
  for (const f of deps) {
    if (fs.existsSync(f)) newest = Math.max(newest, fs.statSync(f).mtimeMs);
  }
  if (fs.existsSync(bin) && fs.statSync(bin).mtimeMs >= newest) return bin;

  const cc = process.env.CC || 'clang';
  const cxx = process.env.CXX || 'clang++';
  const inc = ['-I', __dirname];
  const tmpW = path.join(info.dir, '.c-worker.o');
  const tmpR = path.join(info.dir, '.rules_c.o');
  const tmpE = path.join(info.dir, '.engine.o');
  const cleanup = () => {
    for (const f of [tmpW, tmpR, tmpE]) {
      try { fs.unlinkSync(f); } catch (e) { /* ignore */ }
    }
  };
  const run = (cmd, args, label) => {
    const r = spawnSync(cmd, args, { encoding: 'utf8' });
    if (r.error) throw new Error(`无法运行编译器 ${cmd}（需要 Xcode Command Line Tools）: ${r.error.message}`);
    if (r.status !== 0) {
      throw new Error(`${label}失败: ` + String(r.stderr || r.stdout || '').trim().slice(0, 1200));
    }
  };
  try {
    if (info.kind === 'c') {
      run(cc, ['-O2', '-std=c11', ...inc, C_WORKER, RULES_C, info.file, '-o', bin, '-lm', '-lpthread'], 'C 编译');
    } else {
      run(cc, ['-O2', '-std=c11', ...inc, '-c', C_WORKER, '-o', tmpW], 'c-worker 编译');
      run(cc, ['-O2', '-std=c11', ...inc, '-c', RULES_C, '-o', tmpR], 'rules_c 编译');
      run(cxx, ['-O2', '-std=c++17', ...inc, '-c', info.file, '-o', tmpE], 'C++ 编译');
      run(cxx, [tmpW, tmpR, tmpE, '-o', bin, '-lm', '-lpthread'], 'C++ 链接');
    }
  } finally {
    cleanup();
  }
  return bin;
}

class EngineProcess {
  constructor(enginePath) {
    this.enginePath = path.resolve(enginePath);
    this.info = resolveEngine(enginePath);
    this.proc = null;
    this.starting = null;
    this.buf = '';
    this.lineWaiters = [];
  }

  start() {
    this.close();
    if (!this.info) {
      return Promise.reject(new Error('找不到引擎入口（需要 engine.c 或 engine.cpp）: ' + this.enginePath));
    }
    let bin;
    try {
      bin = compileC(this.info);
    } catch (e) {
      return Promise.reject(e);
    }
    return new Promise((resolve, reject) => {
      let settled = false;
      const proc = spawn(bin, [], { cwd: this.info.dir, stdio: ['pipe', 'pipe', 'ignore'] });
      this.proc = proc;
      this.buf = '';
      this.lineWaiters = [];
      proc.stdout.on('data', (chunk) => {
        this.buf += chunk.toString('utf8');
        let i;
        while ((i = this.buf.indexOf('\n')) >= 0) {
          const line = this.buf.slice(0, i).trim();
          this.buf = this.buf.slice(i + 1);
          this._onLine(line);
        }
      });
      proc.on('error', (e) => {
        if (!settled) {
          settled = true;
          reject(new Error('启动引擎失败: ' + e.message));
        }
        this._failLineWaiters(new Error('启动引擎失败: ' + e.message));
      });
      proc.on('exit', () => {
        if (this.proc === proc) this.proc = null;
        const err = new Error('引擎进程已退出');
        err.code = 'EEXIT';
        this._failLineWaiters(err);
      });
      settled = true;
      resolve();
    });
  }

  _onLine(line) {
    const w = this.lineWaiters.shift();
    if (!w) return;
    clearTimeout(w.timer);
    w.resolve(line);
  }

  _failLineWaiters(err) {
    while (this.lineWaiters.length) {
      const w = this.lineWaiters.shift();
      clearTimeout(w.timer);
      w.reject(err);
    }
  }

  async ensureStarted() {
    if (this.proc) return;
    if (!this.starting) {
      this.starting = this.start().finally(() => { this.starting = null; });
    }
    await this.starting;
  }

  async move(board, side, timeMs, timeoutMs) {
    await this.ensureStarted();
    if (!this.proc) throw new Error('引擎进程未运行');
    return new Promise((resolve, reject) => {
      const t0 = Date.now();
      const w = {};
      w.timer = setTimeout(() => {
        const idx = this.lineWaiters.indexOf(w);
        if (idx >= 0) this.lineWaiters.splice(idx, 1);
        this.close();
        const err = new Error('超时');
        err.code = 'ETIMEDOUT';
        reject(err);
      }, timeoutMs);
      w.resolve = (line) => {
        if (line === 'null') {
          resolve({ ok: true, move: null, ms: Date.now() - t0 });
          return;
        }
        const parts = line.split(/\s+/).map((s) => Number(s));
        if (parts.length !== 4 || parts.some((v) => !Number.isInteger(v))) {
          resolve({ ok: false, error: '引擎输出格式错误: ' + JSON.stringify(line) });
          return;
        }
        resolve({ ok: true, move: parts, ms: Date.now() - t0 });
      };
      w.reject = reject;
      this.lineWaiters.push(w);
      const text = side + ' ' + Math.round(timeMs) + '\n' + board.map((r) => r.join('')).join('\n') + '\n';
      try {
        this.proc.stdin.write(text);
      } catch (e) {
        const idx = this.lineWaiters.indexOf(w);
        if (idx >= 0) this.lineWaiters.splice(idx, 1);
        clearTimeout(w.timer);
        this.close();
        reject(e);
      }
    });
  }

  close() {
    if (this.proc) {
      try { this.proc.kill('SIGKILL'); } catch (e) { /* ignore */ }
    }
    this.proc = null;
    this._failLineWaiters(new Error('引擎已关闭'));
  }
}

module.exports = { EngineProcess, resolveEngine, compileC };
