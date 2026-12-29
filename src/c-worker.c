/*
 * C/C++ 引擎通信壳（项目提供，模型不需要修改）。
 *
 * 文本协议（stdin -> stdout，每步一问一答）：
 *   输入: 一行 "r|b time_ms"，随后 10 行棋盘（每行 9 个字符）
 *   输出: 一行 "fx fy tx ty"（4 个整数），或 "null"（无合法着法）
 *   由 c-worker 调用模型实现的 choose_move(board, side, time_ms, out)。
 */
#include <stdio.h>
#include <string.h>
#include "engine_api.h"

int main(void) {
    char line[256];
    while (fgets(line, sizeof(line), stdin)) {
        char side = 0;
        int time_ms = 0;
        char board[10][9];
        int x, y, bad = 0;
        if (sscanf(line, " %c %d", &side, &time_ms) != 2) continue;
        for (y = 0; y < 10; y++) {
            if (!fgets(line, sizeof(line), stdin)) {
                bad = 1;
                break;
            }
            for (x = 0; x < 9; x++) board[y][x] = line[x];
        }
        if (bad) break;
        {
            int out[4] = {0, 0, 0, 0};
            int ok = choose_move(board, side, time_ms, out);
            if (ok) {
                printf("%d %d %d %d\n", out[0], out[1], out[2], out[3]);
            } else {
                printf("null\n");
            }
            fflush(stdout);
        }
    }
    return 0;
}
