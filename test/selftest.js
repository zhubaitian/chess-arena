'use strict';
/* 快速自测：规则、UCI 坐标、deepseek 引擎、Pikafish（可用时）。 */
const assert = require('assert');
const rules = require('../src/rules');
const pk = require('../src/pikafish');
const { EngineProcess } = require('../src/engine-process');

async function main() {
  const b = rules.initialBoard();
  const moves = rules.legalMoves(b, 'r');
  assert.strictEqual(moves.length, 44, '初始着法数应为 44');
  const set = new Set(moves.map((m) => m.join(',')));
  assert(set.has('1,7,1,4'), '红炮应能走到 (1,4)');
  assert(set.has('1,7,1,0'), '红炮应能隔子吃黑马 (1,0)');
  assert(!set.has('1,7,1,2'), '红炮不能无炮架吃子');

  // 将帅照面
  const b2 = Array.from({ length: rules.ROWS }, () => new Array(rules.COLS).fill('.'));
  b2[9][4] = 'K';
  b2[0][4] = 'k';
  assert(rules.inCheck(b2, 'r') && rules.inCheck(b2, 'b'), '将帅照面应判双方受攻');
  b2[4][4] = 'P';
  assert(!rules.inCheck(b2, 'r') && !rules.inCheck(b2, 'b'), '有棋子隔开则不受攻');

  // 马蹩腿
  const b3 = Array.from({ length: rules.ROWS }, () => new Array(rules.COLS).fill('.'));
  b3[9][4] = 'K';
  b3[0][3] = 'k';
  b3[5][2] = 'N';
  b3[4][2] = 'P';
  assert(!rules.pieceMoves(b3, 2, 5).some((m) => m[0] === 3 && m[1] === 3), '马腿被蹩不能走');
  b3[4][2] = '.';
  assert(rules.pieceMoves(b3, 2, 5).some((m) => m[0] === 3 && m[1] === 3), '马腿无阻挡可以走');

  // 象不过河
  const b4 = Array.from({ length: rules.ROWS }, () => new Array(rules.COLS).fill('.'));
  b4[9][4] = 'K';
  b4[0][3] = 'k';
  b4[5][2] = 'B';
  assert(rules.pieceMoves(b4, 2, 5).some((m) => m[0] === 4 && m[1] === 7), '红相可走到 (4,7)');
  assert(!rules.pieceMoves(b4, 2, 5).some((m) => m[0] === 4 && m[1] === 3), '红相不能过河');

  // UCI 坐标与 FEN
  assert.deepStrictEqual(pk.uciToMove('h2e2'), [7, 7, 4, 7]);
  assert.strictEqual(pk.moveToUci([7, 7, 4, 7]), 'h2e2');
  assert.strictEqual(pk.boardToFen(b, 'r'), 'rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1');

  // deepseek C 引擎（自动编译 + 子进程调用）
  const ep = new EngineProcess(require('path').join(__dirname, '..', 'engines', 'deepseek-v4-flash'));
  await ep.start();
  try {
    const resp = await ep.move(b, 'r', 200, 2200);
    assert(resp.ok && Array.isArray(resp.move) && set.has(resp.move.join(',')), 'deepseek C 引擎返回非法着法');
    console.log('[通过] 规则 + C 引擎 + UCI 坐标自测；deepseek C 首步:', resp.move);
  } finally {
    ep.close();
  }

  if (pk.available()) {
    const pf = new pk.Pikafish();
    await pf.start();
    try {
      const m1 = await pf.bestMove(b, 'r', { depth: 1, timeoutMs: 30000 });
      assert(m1 && set.has(m1.join(',')), 'Pikafish depth1 非法着法');
      await pf.newGame();
      const m2 = await pf.bestMove(b, 'r', { nodes: 1, timeoutMs: 30000 });
      assert(m2 && set.has(m2.join(',')), 'Pikafish nodes1 非法着法');
      console.log('[通过] Pikafish UCI 自测：depth1=%s nodes1=%s', pk.moveToUci(m1), pk.moveToUci(m2));
    } finally {
      pf.close();
    }
  } else {
    console.log('[跳过] 未找到 Pikafish（可用 PIKAFISH_BIN / PIKAFISH_NNUE 指定）');
  }
  console.log('全部自测通过。');
}

main().catch((e) => {
  console.error('[失败]', e);
  process.exitCode = 1;
});
