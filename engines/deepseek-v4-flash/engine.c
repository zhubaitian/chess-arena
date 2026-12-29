/*
 * 中国象棋 AI（模型: deepseek-v4-flash[1m]，C 版）
 * 与 engines/deepseek-v4-flash/index.js 同一算法：
 *   子力评估（过河兵、中路兵加分） + 2 层 alpha-beta 迭代加深，带时间限制。
 * 函数接口见 src/engine_api.h；规则函数见 src/rules_c.h。
 */
#include <stdlib.h>
#include <time.h>
#include "engine_api.h"
#include "rules_c.h"

static long long g_deadline;
static int g_time_up;
static long long g_nodes;

static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + (long long)(ts.tv_nsec / 1000000L);
}

static long long evaluate(const char b[XQ_ROWS][XQ_COLS]) {
    long long score = 0;
    int x, y;
    for (y = 0; y < XQ_ROWS; y++) {
        for (x = 0; x < XQ_COLS; x++) {
            char ch = b[y][x];
            int v;
            if (ch == '.') continue;
            v = xq_value(ch);
            if (ch == 'P') {
                if (y <= 4) v += 25;
                v += (4 - abs(x - 4)) * 2;
            } else if (ch == 'p') {
                if (y >= 5) v += 25;
                v += (4 - abs(x - 4)) * 2;
            }
            score += xq_is_red(ch) ? v : -v;
        }
    }
    return score;
}

/* 吃子优先排序（稳定插入排序，按 JS 版 key 升序） */
static void order_moves(const char b[XQ_ROWS][XQ_COLS], XqMove *moves, int n) {
    int scores[XQ_COLS * XQ_ROWS * 2];
    int i;
    for (i = 0; i < n; i++) {
        XqMove m = moves[i];
        char victim = b[m.ty][m.tx];
        if (victim != '.') {
            scores[i] = -(xq_value(victim) * 10 - xq_value(b[m.fy][m.fx]));
        } else {
            scores[i] = 0;
        }
    }
    for (i = 1; i < n; i++) {
        XqMove km = moves[i];
        int ks = scores[i];
        int j = i - 1;
        while (j >= 0 && scores[j] > ks) {
            moves[j + 1] = moves[j];
            scores[j + 1] = scores[j];
            j--;
        }
        moves[j + 1] = km;
        scores[j + 1] = ks;
    }
}

static long long search(const char b[XQ_ROWS][XQ_COLS], char side, int depth,
                        long long alpha, long long beta) {
    int red = side == 'r';
    XqMove moves[256];
    int n, i;
    long long best;

    g_nodes++;
    if ((g_nodes & 127) == 0 && now_ms() > g_deadline) {
        g_time_up = 1;
        return 0;
    }
    if (depth <= 0) return evaluate(b);

    n = xq_legal_moves(b, side, moves, 256);
    if (n == 0) return red ? -(XQ_MATE + depth) : (XQ_MATE + depth);
    order_moves(b, moves, n);

    best = red ? -XQ_INF : XQ_INF;
    for (i = 0; i < n; i++) {
        char nb[XQ_ROWS][XQ_COLS];
        long long val;
        xq_apply(b, nb, moves[i].fx, moves[i].fy, moves[i].tx, moves[i].ty);
        val = search(nb, red ? 'b' : 'r', depth - 1, alpha, beta);
        if (g_time_up) return 0;
        if (red) {
            if (val > best) best = val;
            if (best > alpha) alpha = best;
        } else {
            if (val < best) best = val;
            if (best < beta) beta = best;
        }
        if (alpha >= beta) break;
    }
    return best;
}

/* 返回 1 = 完整搜完并写入 out；0 = 中途超时（调用方丢弃本次结果）。 */
static int search_root(const char b[XQ_ROWS][XQ_COLS], char side, int depth, XqMove *out) {
    int red = side == 'r';
    XqMove moves[256];
    int n, i, best_i = 0, got = 0;
    long long alpha = -XQ_INF, beta = XQ_INF;
    long long best_val = red ? -XQ_INF : XQ_INF;

    n = xq_legal_moves(b, side, moves, 256);
    if (n == 0) return 0;
    order_moves(b, moves, n);
    for (i = 0; i < n; i++) {
        char nb[XQ_ROWS][XQ_COLS];
        long long val;
        xq_apply(b, nb, moves[i].fx, moves[i].fy, moves[i].tx, moves[i].ty);
        val = search(nb, red ? 'b' : 'r', depth - 1, alpha, beta);
        if (g_time_up) return 0;
        if (red) {
            if (!got || val > best_val) { best_val = val; best_i = i; }
            if (val > alpha) alpha = val;
        } else {
            if (!got || val < best_val) { best_val = val; best_i = i; }
            if (val < beta) beta = val;
        }
        got = 1;
    }
    if (!got) return 0;
    *out = moves[best_i];
    return 1;
}

int choose_move(const char board[XQ_ROWS][XQ_COLS], char side, int time_ms, int out[4]) {
    XqMove moves[256];
    XqMove best;
    int n, depth;

    n = xq_legal_moves(board, side, moves, 256);
    if (n <= 0) return 0;
    best = moves[0];

    if (time_ms < 50) time_ms = 50;
    if (time_ms > 10000) time_ms = 10000;
    g_deadline = now_ms() + (long long)(time_ms * 0.75);

    for (depth = 1; depth <= 2; depth++) {
        XqMove cand;
        g_time_up = 0;
        g_nodes = 0;
        if (search_root(board, side, depth, &cand)) {
            best = cand;
        }
        if (g_time_up) break;
    }

    out[0] = best.fx;
    out[1] = best.fy;
    out[2] = best.tx;
    out[3] = best.ty;
    return 1;
}
