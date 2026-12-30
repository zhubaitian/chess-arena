/*
 * 中国象棋规则引擎（C 版，与 src/rules.js 行为一致），供 C/C++ 引擎 include 使用。
 * 规则：马蹩腿、象塞眼不过河、炮隔子吃、兵/卒过河横走、士象将不出九宫、将帅不能照面。
 */
#include "rules_c.h"

/* 弱符号：引擎若自带同名规则实现（如按 PROMPT.md 单文件生成），以引擎的强定义为准 */
#if defined(__GNUC__) || defined(__clang__)
#define XQ_WEAK __attribute__((weak))
#else
#define XQ_WEAK
#endif
#include <string.h>

XQ_WEAK int xq_value(char ch) {
    switch (ch >= 'a' && ch <= 'z' ? (char)(ch - 'a' + 'A') : ch) {
        case 'K': return 20000;
        case 'R': return 900;
        case 'N': return 400;
        case 'C': return 450;
        case 'A': return 200;
        case 'B': return 200;
        case 'P': return 100;
        default: return 0;
    }
}

XQ_WEAK int xq_is_red(char ch) {
    return ch >= 'A' && ch <= 'Z';
}

XQ_WEAK void xq_initial(char board[XQ_ROWS][XQ_COLS]) {
    static const char *init[XQ_ROWS] = {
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
    };
    int y, x;
    for (y = 0; y < XQ_ROWS; y++)
        for (x = 0; x < XQ_COLS; x++)
            board[y][x] = init[y][x];
}

XQ_WEAK void xq_apply(const char src[XQ_ROWS][XQ_COLS], char dst[XQ_ROWS][XQ_COLS],
              int fx, int fy, int tx, int ty) {
    int y;
    for (y = 0; y < XQ_ROWS; y++) memcpy(dst[y], src[y], XQ_COLS);
    dst[ty][tx] = dst[fy][fx];
    dst[fy][fx] = '.';
}

XQ_WEAK int xq_count_pieces(const char board[XQ_ROWS][XQ_COLS]) {
    int y, x, n = 0;
    for (y = 0; y < XQ_ROWS; y++)
        for (x = 0; x < XQ_COLS; x++)
            if (board[y][x] != '.') n++;
    return n;
}

static const int ORTHO[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
static const int KNIGHT[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};

static void add_move(const char b[XQ_ROWS][XQ_COLS], int red, int x, int y,
                     int *ox, int *oy, int *n, int maxm) {
    char dst;
    if (x < 0 || x >= XQ_COLS || y < 0 || y >= XQ_ROWS) return;
    dst = b[y][x];
    if (dst == '.' || xq_is_red(dst) != red) {
        if (*n < maxm) {
            ox[*n] = x;
            oy[*n] = y;
            (*n)++;
        }
    }
}

static int gen_piece_moves(const char b[XQ_ROWS][XQ_COLS], int x, int y, int *ox, int *oy, int maxm) {
    char ch = b[y][x];
    int t, red, n = 0, i;
    if (ch == '.') return 0;
    t = (ch >= 'a' && ch <= 'z') ? ch - 'a' + 'A' : ch;
    red = xq_is_red(ch);

    if (t == 'K') {
        for (i = 0; i < 4; i++) {
            int nx = x + ORTHO[i][0], ny = y + ORTHO[i][1];
            int in_palace = nx >= 3 && nx <= 5 && (red ? (ny >= 7 && ny <= 9) : (ny >= 0 && ny <= 2));
            if (in_palace) add_move(b, red, nx, ny, ox, oy, &n, maxm);
        }
        /* 飞将：同列无阻挡时可吃对方将/帅 */
        {
            int step = red ? -1 : 1;
            int ny = y + step;
            while (ny >= 0 && ny < XQ_ROWS) {
                if (b[ny][x] != '.') {
                    if (b[ny][x] == (red ? 'k' : 'K')) {
                        if (n < maxm) { ox[n] = x; oy[n] = ny; n++; }
                    }
                    break;
                }
                ny += step;
            }
        }
    } else if (t == 'A') {
        static const int AD[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
        for (i = 0; i < 4; i++) {
            int nx = x + AD[i][0], ny = y + AD[i][1];
            int in_palace = nx >= 3 && nx <= 5 && (red ? (ny >= 7 && ny <= 9) : (ny >= 0 && ny <= 2));
            if (in_palace) add_move(b, red, nx, ny, ox, oy, &n, maxm);
        }
    } else if (t == 'B') {
        static const int ED[4][2] = {{2, 2}, {2, -2}, {-2, 2}, {-2, -2}};
        for (i = 0; i < 4; i++) {
            int nx = x + ED[i][0], ny = y + ED[i][1];
            if (red && ny < 5) continue;
            if (!red && ny > 4) continue;
            if (nx < 0 || nx >= XQ_COLS || ny < 0 || ny >= XQ_ROWS) continue;
            if (b[y + ED[i][1] / 2][x + ED[i][0] / 2] != '.') continue; /* 塞象眼 */
            add_move(b, red, nx, ny, ox, oy, &n, maxm);
        }
    } else if (t == 'N') {
        for (i = 0; i < 8; i++) {
            int dx = KNIGHT[i][0], dy = KNIGHT[i][1];
            int nx = x + dx, ny = y + dy;
            int lx, ly;
            if (nx < 0 || nx >= XQ_COLS || ny < 0 || ny >= XQ_ROWS) continue;
            lx = (dx == 2 || dx == -2) ? x + dx / 2 : x;
            ly = (dy == 2 || dy == -2) ? y + dy / 2 : y;
            if (b[ly][lx] != '.') continue; /* 蹩马腿 */
            add_move(b, red, nx, ny, ox, oy, &n, maxm);
        }
    } else if (t == 'R') {
        for (i = 0; i < 4; i++) {
            int dx = ORTHO[i][0], dy = ORTHO[i][1];
            int nx = x + dx, ny = y + dy;
            while (nx >= 0 && nx < XQ_COLS && ny >= 0 && ny < XQ_ROWS) {
                char dst = b[ny][nx];
                if (dst == '.') {
                    if (n < maxm) { ox[n] = nx; oy[n] = ny; n++; }
                } else {
                    if (xq_is_red(dst) != red) {
                        if (n < maxm) { ox[n] = nx; oy[n] = ny; n++; }
                    }
                    break;
                }
                nx += dx;
                ny += dy;
            }
        }
    } else if (t == 'C') {
        for (i = 0; i < 4; i++) {
            int dx = ORTHO[i][0], dy = ORTHO[i][1];
            int nx = x + dx, ny = y + dy, jumped = 0;
            while (nx >= 0 && nx < XQ_COLS && ny >= 0 && ny < XQ_ROWS) {
                char dst = b[ny][nx];
                if (!jumped) {
                    if (dst == '.') {
                        if (n < maxm) { ox[n] = nx; oy[n] = ny; n++; }
                    } else {
                        jumped = 1;
                    }
                } else if (dst != '.') {
                    if (xq_is_red(dst) != red) {
                        if (n < maxm) { ox[n] = nx; oy[n] = ny; n++; }
                    }
                    break;
                }
                nx += dx;
                ny += dy;
            }
        }
    } else if (t == 'P') {
        int step = red ? -1 : 1;
        int crossed = red ? (y <= 4) : (y >= 5);
        add_move(b, red, x, y + step, ox, oy, &n, maxm);
        if (crossed) {
            add_move(b, red, x - 1, y, ox, oy, &n, maxm);
            add_move(b, red, x + 1, y, ox, oy, &n, maxm);
        }
    }
    return n;
}

XQ_WEAK int xq_piece_moves(const char board[XQ_ROWS][XQ_COLS], int x, int y, int *out_xy, int max_moves) {
    int ox[XQ_COLS * XQ_ROWS], oy[XQ_COLS * XQ_ROWS];
    int n = gen_piece_moves(board, x, y, ox, oy, XQ_COLS * XQ_ROWS);
    int i, m = n < max_moves ? n : max_moves;
    for (i = 0; i < m; i++) {
        out_xy[i * 2] = ox[i];
        out_xy[i * 2 + 1] = oy[i];
    }
    return m;
}

static int square_attacked(const char b[XQ_ROWS][XQ_COLS], int x, int y, int by_red) {
    int i, nx, ny;
    /* 车 / 将帅照面 */
    for (i = 0; i < 4; i++) {
        int dx = ORTHO[i][0], dy = ORTHO[i][1];
        nx = x + dx;
        ny = y + dy;
        while (nx >= 0 && nx < XQ_COLS && ny >= 0 && ny < XQ_ROWS) {
            char ch = b[ny][nx];
            if (ch != '.') {
                if (xq_is_red(ch) == by_red) {
                    char t = (ch >= 'a' && ch <= 'z') ? (char)(ch - 'a' + 'A') : ch;
                    if (t == 'R') return 1;
                    if (t == 'K' && dx == 0) return 1;
                }
                break;
            }
            nx += dx;
            ny += dy;
        }
    }
    /* 炮 */
    for (i = 0; i < 4; i++) {
        int dx = ORTHO[i][0], dy = ORTHO[i][1], screen = 0;
        nx = x + dx;
        ny = y + dy;
        while (nx >= 0 && nx < XQ_COLS && ny >= 0 && ny < XQ_ROWS) {
            char ch = b[ny][nx];
            if (ch != '.') {
                if (!screen) {
                    screen = 1;
                } else {
                    char t = (ch >= 'a' && ch <= 'z') ? (char)(ch - 'a' + 'A') : ch;
                    if (xq_is_red(ch) == by_red && t == 'C') return 1;
                    break;
                }
            }
            nx += dx;
            ny += dy;
        }
    }
    /* 马 */
    for (i = 0; i < 8; i++) {
        int dx = KNIGHT[i][0], dy = KNIGHT[i][1];
        nx = x + dx;
        ny = y + dy;
        if (nx >= 0 && nx < XQ_COLS && ny >= 0 && ny < XQ_ROWS) {
            char ch = b[ny][nx];
            char t = (ch >= 'a' && ch <= 'z') ? (char)(ch - 'a' + 'A') : ch;
            if (ch != '.' && xq_is_red(ch) == by_red && t == 'N') {
                int ddx = x - nx, ddy = y - ny;
                int lx = (ddx == 2 || ddx == -2) ? nx + ddx / 2 : nx;
                int ly = (ddy == 2 || ddy == -2) ? ny + ddy / 2 : ny;
                if (b[ly][lx] == '.') return 1;
            }
        }
    }
    /* 兵 / 卒 */
    if (by_red) {
        if (y + 1 < XQ_ROWS && b[y + 1][x] == 'P') return 1;
        if (y <= 4) {
            if (x - 1 >= 0 && b[y][x - 1] == 'P') return 1;
            if (x + 1 < XQ_COLS && b[y][x + 1] == 'P') return 1;
        }
    } else {
        if (y - 1 >= 0 && b[y - 1][x] == 'p') return 1;
        if (y >= 5) {
            if (x - 1 >= 0 && b[y][x - 1] == 'p') return 1;
            if (x + 1 < XQ_COLS && b[y][x + 1] == 'p') return 1;
        }
    }
    return 0;
}

static int find_king(const char b[XQ_ROWS][XQ_COLS], int red, int *kx, int *ky) {
    char target = red ? 'K' : 'k';
    int y, x;
    for (y = 0; y < XQ_ROWS; y++)
        for (x = 0; x < XQ_COLS; x++)
            if (b[y][x] == target) {
                *kx = x;
                *ky = y;
                return 1;
            }
    return 0;
}

XQ_WEAK int xq_in_check(const char board[XQ_ROWS][XQ_COLS], char side) {
    int red = side == 'r';
    int kx = 0, ky = 0;
    if (!find_king(board, red, &kx, &ky)) return 1;
    return square_attacked(board, kx, ky, !red);
}

XQ_WEAK int xq_legal_moves(const char board[XQ_ROWS][XQ_COLS], char side, XqMove *out, int max_moves) {
    int red = side == 'r';
    int y, x, i, n = 0;
    for (y = 0; y < XQ_ROWS; y++) {
        for (x = 0; x < XQ_COLS; x++) {
            char ch = board[y][x];
            int ox[XQ_COLS * XQ_ROWS], oy[XQ_COLS * XQ_ROWS];
            int m;
            if (ch == '.' || xq_is_red(ch) != red) continue;
            m = gen_piece_moves(board, x, y, ox, oy, XQ_COLS * XQ_ROWS);
            for (i = 0; i < m; i++) {
                char nb[XQ_ROWS][XQ_COLS];
                xq_apply(board, nb, x, y, ox[i], oy[i]);
                if (!xq_in_check(nb, side)) {
                    if (n < max_moves) {
                        out[n].fx = x;
                        out[n].fy = y;
                        out[n].tx = ox[i];
                        out[n].ty = oy[i];
                        n++;
                    }
                }
            }
        }
    }
    return n;
}
