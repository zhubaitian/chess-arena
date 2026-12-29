#!/usr/bin/env node
'use strict';
/*
 * 中国象棋模型引擎评测：被测模型 vs Pikafish 擂主（10 级，整数 0~10 分）。
 *
 * 档位（src/pikafish.js TIERS，从弱到强）:
 *   1 入门 nodes 1 | 2 新手 nodes 3 | 3 学徒 nodes 8 | 4 见习 nodes 20 |
 *   5 小白 depth 1 | 6 初级 depth 2 | 7 中级 depth 3 | 8 高级 depth 6 |
 *   9 大师 depth 10 | 10 特级 depth 16
 * 每一级下 1 局（被测引擎执红先行，擂主执黑，不换先）：
 *   胜 → 打败该级，得 1 分并继续挑战下一级；
 *   和棋 或 被击败 → 立即停止（更高等级记 0 分）。
 *   总分 = 打败的级数，整数 0 ~ 10 分。
 * 前置门槛：引擎能加载、在几个测试局面返回合法着法；否则总分 0。
 *
 * 被测引擎在子进程里运行；每步超时（timeMs + 2000ms 冗量）或崩溃、返回非法着法、
 * 存在合法着法却返回 null，都判该局负。
 * 三次重复局面 / 连续 120 手无吃子 / 300 手上限 → 判和。
 *
 * 用法:
 *   node src/eval.js --engine deepseek-v4-flash
 *   node src/eval.js --engine deepseek-v4-flash --time-ms 200 --games 2
 */
const fs = require('fs');
const path = require('path');
const rules = require('./rules');
const pk = require('./pikafish');
const { EngineProcess, resolveEngine } = require('./engine-process');

const ROOT = path.resolve(__dirname, '..');
const ENGINES_DIR = path.join(ROOT, 'engines');
const RESULTS_DIR = path.join(ROOT, 'results');
const GRACE_MS = 2000;
const MAX_PLIES = 300;
const NO_CAPTURE_PLIES = 120;
const PF_TIMEOUT_MS = 30000;

function printHelp() {
  console.log(`用法: node src/eval.js --engine <引擎目录名> [选项]
  --engine <name>     engines/<name>/ 被测引擎（engine.c / engine.cpp，必填）
  --time-ms <ms>      被测引擎每步时间预算（默认 200）
  --games <n>         每一级对局数（默认 1，模型执红先行，不换先）
  --no-save           不写 results/<engine>.json
  --pikafish <path>   指定 Pikafish 可执行文件
  --nnue <path>       指定 pikafish.nnue 权重文件`);
}

function parseArgs(argv) {
  const a = { timeMs: 200, games: 1, engine: null, save: true, pikafishBin: null, nnue: null };
  for (let i = 0; i < argv.length; i++) {
    const k = argv[i];
    const val = () => argv[++i];
    if (k === '--engine') a.engine = val();
    else if (k === '--time-ms') a.timeMs = Number(val());
    else if (k === '--games') a.games = Number(val());
    else if (k === '--no-save') a.save = false;
    else if (k === '--pikafish') a.pikafishBin = val();
    else if (k === '--nnue') a.nnue = val();
    else if (k === '--help' || k === '-h') { printHelp(); process.exit(0); }
    else { console.error('[失败] 未知参数: ' + k); process.exit(1); }
  }
  return a;
}

function boardKey(board) {
  return board.map((r) => r.join('')).join('');
}

function makeCheckPosition() {
  const b = Array.from({ length: rules.ROWS }, () => new Array(rules.COLS).fill('.'));
  b[0][4] = 'k';
  b[9][4] = 'K';
  b[5][4] = 'R'; // 红车沿 4 路将军
  return b;
}

async function gatePositions(pf) {
  const positions = [{ board: rules.initialBoard(), side: 'r', label: '初始局面(红先)' }];
  let board = rules.initialBoard();
  let side = 'r';
  const targets = { 4: '第4手后', 10: '第10手后', 18: '第18手后' };
  for (let ply = 1; ply <= 18; ply++) {
    const mv = await pf.bestMove(board, side, { depth: 1, timeoutMs: PF_TIMEOUT_MS });
    if (!mv) break;
    board = rules.applyMove(board, mv[0], mv[1], mv[2], mv[3]);
    side = side === 'r' ? 'b' : 'r';
    if (targets[ply]) {
      positions.push({
        board: rules.cloneBoard(board),
        side,
        label: targets[ply] + (side === 'r' ? '(红走)' : '(黑走)'),
      });
    }
  }
  positions.push({ board: makeCheckPosition(), side: 'b', label: '被将军局面(黑方必须应将)' });
  return positions;
}

async function gateCheck(engine, positions, timeMs) {
  const checks = [];
  let ok = true;
  for (const pos of positions) {
    const legal = new Set(rules.legalMoves(pos.board, pos.side).map((m) => m.join(',')));
    const rec = { label: pos.label, side: pos.side, ok: false, detail: '' };
    try {
      const resp = await engine.move(pos.board, pos.side, timeMs, timeMs + GRACE_MS);
      if (!resp.ok) {
        rec.detail = '引擎报错: ' + resp.error;
      } else if (resp.move === null || resp.move === undefined) {
        rec.detail = `返回 null（局面存在 ${legal.size} 个合法着法）`;
      } else if (!legal.has(resp.move.join(','))) {
        rec.detail = '非法着法 ' + JSON.stringify(resp.move);
      } else {
        rec.ok = true;
        rec.detail = `合法着法 ${JSON.stringify(resp.move)}（${Number(resp.ms).toFixed(1)} ms）`;
      }
    } catch (e) {
      if (e.code === 'ETIMEDOUT') rec.detail = `超时（> ${timeMs + GRACE_MS} ms）`;
      else rec.detail = '异常: ' + e.message;
    }
    checks.push(rec);
    if (!rec.ok) ok = false;
  }
  return { ok, checks };
}

/** 返回 [candidateResult, detail, plies]；candidateResult ∈ 'win' | 'draw' | 'loss'。 */
async function playGame(engine, pf, tier, candidateRed, timeMs) {
  let board = rules.initialBoard();
  let side = 'r';
  let pieces = rules.countPieces(board);
  let lastCapturePly = 0;
  let plies = 0;
  const posCounts = new Map([[boardKey(board) + side, 1]]);

  while (plies < MAX_PLIES) {
    const candTurn = (side === 'r') === candidateRed;
    let mv;
    if (candTurn) {
      let resp;
      try {
        resp = await engine.move(board, side, timeMs, timeMs + GRACE_MS);
      } catch (e) {
        if (e.code === 'ETIMEDOUT') return ['loss', `被测引擎超时（> ${timeMs + GRACE_MS} ms）`, plies];
        return ['loss', '被测引擎异常: ' + e.message, plies];
      }
      if (!resp.ok) return ['loss', '被测引擎报错: ' + resp.error, plies];
      if (resp.move === null || resp.move === undefined) return ['loss', '被测引擎返回 null（存在合法着法）', plies];
      if (!Array.isArray(resp.move) || resp.move.length !== 4 || resp.move.some((v) => !Number.isInteger(v))) {
        return ['loss', '着法格式错误: ' + JSON.stringify(resp.move), plies];
      }
      mv = resp.move;
      const legal = new Set(rules.legalMoves(board, side).map((m) => m.join(',')));
      if (!legal.has(mv.join(','))) return ['loss', `非法着法 ${JSON.stringify(mv)}`, plies];
    } else {
      const opts = tier.mode === 'depth'
        ? { depth: tier.value, timeoutMs: PF_TIMEOUT_MS }
        : { nodes: tier.value, timeoutMs: PF_TIMEOUT_MS };
      mv = await pf.bestMove(board, side, opts);
      if (!mv) return ['loss', 'Pikafish 无着法', plies];
      const legal = new Set(rules.legalMoves(board, side).map((m) => m.join(',')));
      if (!legal.has(mv.join(','))) throw new Error('Pikafish 返回非法着法 ' + JSON.stringify(mv));
    }

    board = rules.applyMove(board, mv[0], mv[1], mv[2], mv[3]);
    plies++;
    const np = rules.countPieces(board);
    if (np < pieces) {
      lastCapturePly = plies;
      pieces = np;
    }
    const nside = side === 'r' ? 'b' : 'r';
    if (rules.legalMoves(board, nside).length === 0) {
      const moverWon = (side === 'r') === candidateRed;
      const how = rules.inCheck(board, nside) ? '被将死' : '困毙';
      const who = nside === 'b' ? '黑方' : '红方';
      return [moverWon ? 'win' : 'loss', `${who}${how}，共 ${plies} 手`, plies];
    }
    if (plies - lastCapturePly >= NO_CAPTURE_PLIES) {
      return ['draw', `${NO_CAPTURE_PLIES} 手无吃子判和`, plies];
    }
    const key = boardKey(board) + nside;
    const cnt = (posCounts.get(key) || 0) + 1;
    posCounts.set(key, cnt);
    if (cnt >= 3) return ['draw', '同一局面出现 3 次判和', plies];
    side = nside;
  }
  return ['draw', `达到 ${MAX_PLIES} 手上限判和`, plies];
}

async function main() {
  const args = parseArgs(process.argv.slice(2));
  if (!args.engine) {
    console.error('[失败] 请用 --engine <引擎目录名> 指定被测引擎（engines/<name>/ 下的 engine.c 或 engine.cpp）');
    return 1;
  }
  if (!Number.isFinite(args.games) || args.games < 1) {
    console.error('[失败] --games 至少为 1');
    return 1;
  }
  if (!Number.isFinite(args.timeMs) || args.timeMs < 1) {
    console.error('[失败] --time-ms 必须大于 0');
    return 1;
  }
  const engineId = args.engine;
  const engineDir = path.join(ENGINES_DIR, engineId);
  const engineInfo = resolveEngine(engineDir);
  if (!engineInfo) {
    console.error('[失败] 找不到被测引擎（engines/' + engineId + '/ 下需有 engine.c 或 engine.cpp）');
    return 1;
  }
  const engineFile = engineInfo.file;
  let meta = {};
  try {
    meta = JSON.parse(fs.readFileSync(path.join(engineDir, 'engine.json'), 'utf8'));
  } catch (e) { meta = {}; }
  const modelName = meta.model || engineId;
  const pfOpts = { bin: args.pikafishBin, nnue: args.nnue };
  if (!pk.available(pfOpts)) {
    const rp = pk.resolvePaths(pfOpts);
    console.error(`[失败] 找不到 Pikafish 或 NNUE 权重（bin=${rp.bin} nnue=${rp.nnue}）`);
    return 1;
  }

  console.log(`被测引擎: ${engineId}  (model: ${modelName})`);
  console.log(`引擎文件: ${engineFile}`);
  console.log(`擂主    : Pikafish  ${pk.resolvePaths(pfOpts).bin}`);
  console.log(`设置    : 每步 ${args.timeMs} ms + 冗余 ${GRACE_MS} ms；每级 ${args.games} 局`);

  const pf = new pk.Pikafish(pfOpts);
  const engine = new EngineProcess(engineFile);
  const result = {
    engine: engineId,
    model: modelName,
    evaluatedAt: new Date().toISOString(),
    settings: { timeMs: args.timeMs, graceMs: GRACE_MS, gamesPerTier: args.games, tiers: pk.TIERS },
    gate: { ok: false, checks: [] },
    tiers: [],
    total: 0,
  };
  let exitCode = 0;
  try {
    await pf.start();

    // ---- 1) 合法性门槛 ----
    try {
      await engine.start();
    } catch (e) {
      result.gate.checks.push({ label: '引擎加载', ok: false, detail: e.message });
      console.log('[门槛] 失败: ' + e.message);
      console.log('\n总分: 0 / 10');
      saveResult(args, engineId, result);
      return 0;
    }
    const positions = await gatePositions(pf);
    const gate = await gateCheck(engine, positions, args.timeMs);
    result.gate = gate;
    console.log('\n[门槛] 引擎加载 OK；测试局面合法性：');
    for (const c of gate.checks) {
      console.log(`   ${c.ok ? '[通过]' : '[失败]'} ${c.label.padEnd(22, '　')} ${c.detail}`);
    }
    if (!gate.ok) {
      console.log('\n合法性门槛未通过，总分: 0 / 10');
      saveResult(args, engineId, result);
      return 0;
    }

    // ---- 2) 10 级闯关：打败一级得 1 分（得分率 > 0.5） ----
    console.log('\n等级 名称   条件          对局结果（模型视角）                  结果');
    let total = 0;
    for (const tier of pk.TIERS) {
      const level = result.tiers.length + 1;
      const condition = `${tier.mode} ${tier.value}`;
      const games = [];
      let stoppedEarly = false;
      for (let g = 0; g < args.games; g++) {
        const candRed = true;  // 不换先：模型固定执红
        await pf.newGame();
        let out;
        try {
          out = await playGame(engine, pf, tier, candRed, args.timeMs);
        } catch (e) {
          // 擂主自身异常：重启 Pikafish 重试一次
          try {
            pf.close();
            await pf.start();
            await pf.newGame();
            out = await playGame(engine, pf, tier, candRed, args.timeMs);
          } catch (e2) {
            console.error('[失败] 擂主 Pikafish 出错: ' + e.message + ' / ' + e2.message);
            exitCode = 2;
            throw e2;
          }
        }
        games.push({ candidateSide: candRed ? 'r' : 'b', result: out[0], detail: out[1], plies: out[2] });
        if (out[0] !== 'win') {
          stoppedEarly = true;  // 打和 或 被击败：立即停止
          break;
        }
      }
      const passed = !stoppedEarly && games.length === args.games && games.every((g) => g.result === 'win');
      const score = passed ? 1 : 0;
      total += score;
      const brief = games.map((g) => '执' + (g.candidateSide === 'r' ? '红' : '黑') + ':' + (g.result === 'win' ? '胜' : g.result === 'draw' ? '和' : '负')).join(' | ');
      const details = games.map((g) => (g.candidateSide === 'r' ? '执红' : '执黑') + '(' + g.detail + ')').join('; ');
      console.log(String(level).padEnd(4, ' ') + ' ' + tier.name.padEnd(4, '　') + ' ' + condition.padEnd(12, ' ') + ' ' + brief.padEnd(36, ' ') + ' ' + (passed ? '打败 +1 分' : '未打败 +0 分'));
      console.log('       明细: ' + details);
      result.tiers.push({
        level, name: tier.name, mode: tier.mode, value: tier.value,
        games, passed, score,
      });
      if (!passed) {
        const last = games[games.length - 1];
        const how = last.result === 'draw' ? '打和' : (last.result === 'loss' ? '被击败' : '未全胜');
        console.log('       → 第 ' + level + ' 级' + how + '，停止挑战更高等级。');
        break;
      }
    }
    result.total = total;
    console.log(`\n总分: ${total} / 10  (打败 ${total} 级)`);
    saveResult(args, engineId, result);
    return exitCode;
  } finally {
    engine.close();
    pf.close();
  }
}

function saveResult(args, engineId, result) {
  if (!args.save) return;
  try {
    fs.mkdirSync(RESULTS_DIR, { recursive: true });
    const out = path.join(RESULTS_DIR, engineId + '.json');
    fs.writeFileSync(out, JSON.stringify(result, null, 2) + '\n', 'utf8');
    console.log('结果已保存: ' + out);
  } catch (e) {
    console.log('[提示] 保存结果失败: ' + e.message);
  }
}

if (require.main === module) {
  main().then((code) => {
    process.exitCode = code || 0;
  }).catch((e) => {
    console.error('[失败] ' + ((e && e.stack) || e));
    process.exitCode = 1;
  });
}

module.exports = { playGame, gatePositions, gateCheck, makeCheckPosition, boardKey, GRACE_MS, MAX_PLIES, NO_CAPTURE_PLIES };
