/*
 * C 引擎模板：
 *   1) 复制本目录为 engines/<模型名>/
 *   2) 修改 engine.json
 *   3) 实现 choose_move(board, side, time_ms, out)
 *   项目会自动用 clang 编译并与 c-worker.c、rules_c.c 链接，无需手动编译。
 *
 * 可用规则函数见 rules_c.h（#include "rules_c.h"，编译时 -I src 已配置）：
 *   xq_legal_moves / xq_apply / xq_in_check / xq_piece_moves / xq_value / xq_count_pieces 等
 */
#include <stdlib.h>
#include "engine_api.h"
#include "rules_c.h"

int choose_move(const char board[XQ_ROWS][XQ_COLS], char side, int time_ms, int out[4]) {
    XqMove moves[256];
    int n, i;
    (void)time_ms;
    n = xq_legal_moves(board, side, moves, 256);
    if (n <= 0) return 0;  /* 无合法着法 */
    /* 示例：随机走一步合法着法 —— 请替换成你的算法 */
    i = rand() % n;
    out[0] = moves[i].fx;
    out[1] = moves[i].fy;
    out[2] = moves[i].tx;
    out[3] = moves[i].ty;
    return 1;
}
