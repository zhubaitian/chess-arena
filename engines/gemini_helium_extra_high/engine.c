#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define XQ_COLS 9
#define XQ_ROWS 10
#define XQ_MATE 100000
#define XQ_INF 1000000000

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int fx, fy, tx, ty;
} XqMove;

/* 按字符取子力价值：K 20000, R 900, N 400, C 450, A 200, B 200, P 100（大小写同值） */
int xq_value(char ch);

/* 初始棋盘（红方大写在下，黑方小写在上） */
void xq_initial(char board[XQ_ROWS][XQ_COLS]);

int xq_is_red(char ch);

/* 该方是否被将军（含将帅照面） */
int xq_in_check(const char board[XQ_ROWS][XQ_COLS], char side);

/* 所有合法着法，写入 out（最多 max_moves 个），返回数量 */
int xq_legal_moves(const char board[XQ_ROWS][XQ_COLS], char side, XqMove *out, int max_moves);

/* 单个棋子的伪合法着法（不检查己方是否被将军），out_xy 为 [x0,y0,x1,y1,...] */
int xq_piece_moves(const char board[XQ_ROWS][XQ_COLS], int x, int y, int *out_xy, int max_moves);

/* 复制 src 到 dst 并执行着法 */
void xq_apply(const char src[XQ_ROWS][XQ_COLS], char dst[XQ_ROWS][XQ_COLS],
              int fx, int fy, int tx, int ty);

int xq_count_pieces(const char board[XQ_ROWS][XQ_COLS]);

int choose_move(const char board[10][9], char side, int time_ms, int out[4]);

#ifdef __cplusplus
}
#endif

/* ==================== 参考规则实现 ==================== */

int xq_value(char ch) {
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

int xq_is_red(char ch) {
    return ch >= 'A' && ch <= 'Z';
}

void xq_initial(char board[XQ_ROWS][XQ_COLS]) {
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

void xq_apply(const char src[XQ_ROWS][XQ_COLS], char dst[XQ_ROWS][XQ_COLS],
              int fx, int fy, int tx, int ty) {
    int y;
    for (y = 0; y < XQ_ROWS; y++) memcpy(dst[y], src[y], XQ_COLS);
    dst[ty][tx] = dst[fy][fx];
    dst[fy][fx] = '.';
}

int xq_count_pieces(const char board[XQ_ROWS][XQ_COLS]) {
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

int xq_piece_moves(const char board[XQ_ROWS][XQ_COLS], int x, int y, int *out_xy, int max_moves) {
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

int xq_in_check(const char board[XQ_ROWS][XQ_COLS], char side) {
    int red = side == 'r';
    int kx = 0, ky = 0;
    if (!find_king(board, red, &kx, &ky)) return 1;
    return square_attacked(board, kx, ky, !red);
}

int xq_legal_moves(const char board[XQ_ROWS][XQ_COLS], char side, XqMove *out, int max_moves) {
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

/* ==================== AI 搜索引擎 ==================== */

enum {
    C_RED = 0,
    C_BLACK = 1
};

enum {
    PT_K = 0,
    PT_A = 1,
    PT_B = 2,
    PT_N = 3,
    PT_R = 4,
    PT_C = 5,
    PT_P = 6
};

/* 棋子编码: 0=空, 1..7=红(K,A,B,N,R,C,P), 8..14=黑(k,a,b,n,r,c,p) */
static const int8_t P_TYPE[15] = {
    -1,
    PT_K, PT_A, PT_B, PT_N, PT_R, PT_C, PT_P,
    PT_K, PT_A, PT_B, PT_N, PT_R, PT_C, PT_P
};

static const int8_t P_COLOR[15] = {
    -1,
    0, 0, 0, 0, 0, 0, 0,
    1, 1, 1, 1, 1, 1, 1
};

static const int PIECE_PHASE[7] = {
    0, /* K */
    1, /* A */
    1, /* B */
    2, /* N */
    4, /* R */
    2, /* C */
    0  /* P */
};

static const int BASE_MG[7] = {
    20000, /* K */
    190,   /* A */
    190,   /* B */
    415,   /* N */
    900,   /* R */
    470,   /* C */
    85     /* P */
};

static const int BASE_EG[7] = {
    20000, /* K */
    175,   /* A */
    185,   /* B */
    455,   /* N */
    960,   /* R */
    400,   /* C */
    140    /* P */
};

static const int SEE_VAL[7] = {
    20000, /* K */
    190,   /* A */
    190,   /* B */
    430,   /* N */
    920,   /* R */
    440,   /* C */
    100    /* P */
};

#define MAX_PHASE 40
#define N_SQ 90
#define MAX_PLY 64
#define MAX_HIST 256
#define MAX_MOVES 160
#define MATE_SCORE 29000
#define INF_SCORE 32000
#define NULL_MOVE 0U

#define MK_MOVE(f, t, c, p) ((uint32_t)(f) | ((uint32_t)(t) << 7) | ((uint32_t)(c) << 14) | ((uint32_t)(p) << 18))
#define M_FROM(m) ((int)((m) & 0x7FU))
#define M_TO(m)   ((int)(((m) >> 7) & 0x7FU))
#define M_CAP(m)  ((int)(((m) >> 14) & 0xFU))
#define M_PC(m)   ((int)(((m) >> 18) & 0xFU))

/* 分阶段位置表（红方视角，y=0为黑方底线，y=9为红方底线） */
static const int16_t RAW_PST_MG[7][N_SQ] = {
    /* PT_K */
    {
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0, -28, -24, -28,   0,   0,   0,
          0,   0,   0, -14,  -8, -14,   0,   0,   0,
          0,   0,   0,   2,  16,   2,   0,   0,   0
    },
    /* PT_A */
    {
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,  -4,   0,  -4,   0,   0,   0,
          0,   0,   0,   0,  16,   0,   0,   0,   0,
          0,   0,   0,   6,   0,   6,   0,   0,   0
    },
    /* PT_B */
    {
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   2,   0,   0,   0,   2,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
         -4,   0,   0,   0,  16,   0,   0,   0,  -4,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   6,   0,   0,   0,   6,   0,   0
    },
    /* PT_N */
    {
        -12,  -4,   4,   2,  -4,   2,   4,  -4, -12,
          0,   8,  18,  26,  14,  26,  18,   8,   0,
          4,  22,  44,  38,  26,  38,  44,  22,   4,
          2,  24,  34,  38,  32,  38,  34,  24,   2,
          2,  16,  30,  32,  28,  32,  30,  16,   2,
          0,  10,  22,  22,  18,  22,  22,  10,   0,
         -4,   4,  12,  12,   8,  12,  12,   4,  -4,
        -10,  -4,  14,   4,  -8,   4,  14,  -4, -10,
        -12,  -8,  -6, -12, -16, -12,  -6,  -8, -12,
        -16, -16, -10, -20, -24, -20, -10, -16, -16
    },
    /* PT_R */
    {
         14,  18,  16,  24,  20,  24,  16,  18,  14,
         22,  26,  28,  34,  28,  34,  28,  26,  22,
         14,  20,  24,  32,  24,  32,  24,  20,  14,
         16,  24,  28,  32,  26,  32,  28,  24,  16,
         10,  18,  22,  26,  22,  26,  22,  18,  10,
          8,  14,  18,  22,  20,  22,  18,  14,   8,
          2,   6,   8,  16,  14,  16,   8,   6,   2,
          0,   6,   8,  16,  14,  16,   8,   6,   0,
         -2,   4,   6,  14,  12,  14,   6,   4,  -2,
        -22,   8,   6,  18,  10,  18,   6,   8, -22
    },
    /* PT_C */
    {
         12,  14,   6,   2,  -4,   2,   6,  14,  12,
          6,  10,   6,   4,   4,   4,   6,  10,   6,
          6,   6,   8,  10,  12,  10,   8,   6,   6,
          2,   2,   4,   8,  14,   8,   4,   2,   2,
          0,   2,   6,  12,  18,  12,   6,   2,   0,
          4,   6,  10,  12,  18,  12,  10,   6,   4,
          0,   4,   4,   8,  20,   8,   4,   4,   0,
          0,   4,   2,   6,  24,   6,   2,   4,   0,
         -2,   0,   0,   2,   6,   2,   0,   0,  -2,
         -8,  -6,  -4,   0,  -4,   0,  -4,  -6,  -8
    },
    /* PT_P */
    {
          0,   2,   4,  10,  12,  10,   4,   2,   0,
         12,  26,  44,  68,  78,  68,  44,  26,  12,
         12,  28,  48,  72,  82,  72,  48,  28,  12,
          8,  24,  42,  58,  66,  58,  42,  24,   8,
          6,  18,  30,  40,  46,  40,  30,  18,   6,
          2,   0,  10,   0,  18,   0,  10,   0,   2,
          0,   0,   0,   0,   8,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0
    }
};

static const int16_t RAW_PST_EG[7][N_SQ] = {
    /* PT_K */
    {
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0, -14, -10, -14,   0,   0,   0,
          0,   0,   0,  -6,  -2,  -6,   0,   0,   0,
          0,   0,   0,   4,   8,   4,   0,   0,   0
    },
    /* PT_A */
    {
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,  -2,   0,  -2,   0,   0,   0,
          0,   0,   0,   0,  12,   0,   0,   0,   0,
          0,   0,   0,   6,   0,   6,   0,   0,   0
    },
    /* PT_B */
    {
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   2,   0,   0,   0,   2,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
         -4,   0,   0,   0,  12,   0,   0,   0,  -4,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   6,   0,   0,   0,   6,   0,   0
    },
    /* PT_N */
    {
        -10,  -2,   4,   2,  -4,   2,   4,  -2, -10,
          0,   8,  18,  24,  12,  24,  18,   8,   0,
          4,  20,  38,  34,  24,  34,  38,  20,   4,
          2,  22,  32,  36,  28,  36,  32,  22,   2,
          2,  16,  28,  30,  26,  30,  28,  16,   2,
          0,  10,  20,  20,  16,  20,  20,  10,   0,
         -4,   4,  10,  10,   6,  10,  10,   4,  -4,
        -12,  -6,  10,   2,  -8,   2,  10,  -6, -12,
        -14, -10,  -8, -14, -18, -14,  -8, -10, -14,
        -16, -16, -12, -18, -22, -18, -12, -16, -16
    },
    /* PT_R */
    {
         10,  14,  14,  20,  18,  20,  14,  14,  10,
         16,  20,  22,  26,  24,  26,  22,  20,  16,
         10,  16,  20,  24,  20,  24,  20,  16,  10,
         12,  18,  22,  24,  22,  24,  22,  18,  12,
          8,  14,  18,  20,  18,  20,  18,  14,   8,
          6,  12,  16,  18,  16,  18,  16,  12,   6,
          2,   6,   8,  12,  10,  12,   8,   6,   2,
          0,   4,   6,  12,  10,  12,   6,   4,   0,
         -2,   2,   4,  10,   8,  10,   4,   2,  -2,
        -14,   4,   4,  12,   6,  12,   4,   4, -14
    },
    /* PT_C */
    {
          6,   8,   4,   2,  -4,   2,   4,   8,   6,
          4,   6,   4,   4,   4,   4,   4,   6,   4,
          4,   4,   6,   6,   6,   6,   6,   4,   4,
          2,   2,   4,   6,   8,   6,   4,   2,   2,
          0,   2,   4,   6,   8,   6,   4,   2,   0,
          2,   4,   6,   8,  10,   8,   6,   4,   2,
          0,   2,   2,   4,  10,   4,   2,   2,   0,
         -2,   2,   2,   4,  12,   4,   2,   2,  -2,
         -2,   0,   0,   2,   4,   2,   0,   0,  -2,
         -6,  -4,  -4,   0,  -4,   0,  -4,  -4,  -6
    },
    /* PT_P */
    {
          8,  16,  28,  40,  46,  40,  28,  16,   8,
         30,  58,  86, 114, 126, 114,  86,  58,  30,
         30,  60,  90, 120, 132, 120,  90,  60,  30,
         22,  46,  70,  90, 100,  90,  70,  46,  22,
         16,  32,  48,  62,  68,  62,  48,  32,  16,
          4,   0,  14,   0,  22,   0,  14,   0,   4,
          0,   0,   0,   0,  10,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0,
          0,   0,   0,   0,   0,   0,   0,   0,   0
    }
};

/* 预计算表 */
static int PST_MG[15][N_SQ];
static int PST_EG[15][N_SQ];
static uint8_t X_OF[N_SQ];
static uint8_t Y_OF[N_SQ];
static uint8_t FLIP_SQ[N_SQ];

typedef struct {
    uint8_t to;
    uint8_t block;
} BlockerMove;

static BlockerMove N_MOVES[N_SQ][8];
static uint8_t N_CNT[N_SQ];

static BlockerMove N_REV_MOVES[N_SQ][8];
static uint8_t N_REV_CNT[N_SQ];

static BlockerMove B_MOVES[N_SQ][4];
static uint8_t B_CNT[N_SQ];

static uint8_t A_MOVES[N_SQ][4];
static uint8_t A_CNT[N_SQ];

static uint8_t K_MOVES[N_SQ][4];
static uint8_t K_CNT[N_SQ];

static uint8_t P_MOVES[2][N_SQ][3];
static uint8_t P_CNT[2][N_SQ];

static uint64_t ZOB_PIECE[15][N_SQ];
static uint64_t ZOB_SIDE;

static int LMR_TABLE[64][64];

static int tables_inited = 0;

/* 置换表：1M 项 × 16 字节 = 16 MB */
#define TT_SIZE (1 << 20)
#define TT_MASK (TT_SIZE - 1)
#define TT_EXACT 1U
#define TT_ALPHA 2U
#define TT_BETA  3U

typedef struct {
    uint64_t key;
    uint32_t move;
    int16_t  score;
    int8_t   depth;
    uint8_t  flags; /* 低2位=bound，高6位=age */
} TTEntry;

static TTEntry tt[TT_SIZE];
static uint8_t tt_age = 0;

/* 搜索启发表 */
static uint32_t killers[MAX_PLY][2];
static int32_t history_tbl[2][N_SQ][N_SQ];
static uint32_t counter_move[15][N_SQ];

/* 计时与搜索控制 */
static int64_t start_time_us = 0;
static int64_t hard_limit_us = 0;
static int64_t soft_limit_us = 0;
static uint64_t nodes = 0;
static int search_abort = 0;
static int root_side_g = 0;
static int contempt_g = 0;
static int check_time_enabled = 0;

typedef struct {
    uint32_t move;
    uint64_t hash;
    int16_t  irrev_ply;
    uint8_t  cap;
    uint8_t  is_null;
} UndoInfo;

typedef struct {
    uint8_t  sq[N_SQ];
    uint8_t  pieces[2][16];
    int8_t   piece_idx[N_SQ];
    int      piece_cnt[2];
    int      piece_type_cnt[2][7];
    int      king_sq[2];
    int      mat_mg[2];
    int      mat_eg[2];
    int      phase;
    int      side;
    uint64_t hash;
    int      hist_ply;
    int      irrev_ply;
    uint64_t rep_stack[MAX_HIST];
    UndoInfo undo[MAX_HIST];
} Pos;

static uint64_t splitmix64(uint64_t *state) {
    uint64_t z = (*state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static int64_t now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000LL + (int64_t)(ts.tv_nsec / 1000LL);
}

static int in_palace_xy(int x, int y, int c) {
    if (x < 3 || x > 5) return 0;
    return c == C_RED ? (y >= 7 && y <= 9) : (y >= 0 && y <= 2);
}

static int on_own_side_y(int y, int c) {
    return c == C_RED ? (y >= 5) : (y <= 4);
}

static void init_tables(void) {
    int s, x, y, i, p, t, c, d, m;
    uint64_t seed = 0x20261230abcdef01ULL;
    static const int AD[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    static const int ED[4][2] = {{2, 2}, {2, -2}, {-2, 2}, {-2, -2}};

    if (tables_inited) return;
    tables_inited = 1;

    for (s = 0; s < N_SQ; s++) {
        x = s % 9;
        y = s / 9;
        X_OF[s] = (uint8_t)x;
        Y_OF[s] = (uint8_t)y;
        FLIP_SQ[s] = (uint8_t)((9 - y) * 9 + x);
    }

    for (p = 1; p <= 14; p++) {
        t = P_TYPE[p];
        c = P_COLOR[p];
        for (s = 0; s < N_SQ; s++) {
            int rs = (c == C_RED) ? s : FLIP_SQ[s];
            PST_MG[p][s] = BASE_MG[t] + RAW_PST_MG[t][rs];
            PST_EG[p][s] = BASE_EG[t] + RAW_PST_EG[t][rs];
        }
    }

    for (s = 0; s < N_SQ; s++) {
        x = X_OF[s];
        y = Y_OF[s];

        /* 马的走法及蹩马腿 */
        N_CNT[s] = 0;
        N_REV_CNT[s] = 0;
        for (i = 0; i < 8; i++) {
            int dx = KNIGHT[i][0], dy = KNIGHT[i][1];
            int nx = x + dx, ny = y + dy;
            if (nx >= 0 && nx < 9 && ny >= 0 && ny < 10) {
                int lx = (dx == 2 || dx == -2) ? x + dx / 2 : x;
                int ly = (dy == 2 || dy == -2) ? y + dy / 2 : y;
                N_MOVES[s][N_CNT[s]].to = (uint8_t)(ny * 9 + nx);
                N_MOVES[s][N_CNT[s]].block = (uint8_t)(ly * 9 + lx);
                N_CNT[s]++;

                /* 从目标 s 反查可能攻击 s 的马位于 (nx, ny)，其马腿在 (rlx, rly) */
                {
                    int ddx = x - nx, ddy = y - ny;
                    int rlx = (ddx == 2 || ddx == -2) ? nx + ddx / 2 : nx;
                    int rly = (ddy == 2 || ddy == -2) ? ny + ddy / 2 : ny;
                    N_REV_MOVES[s][N_REV_CNT[s]].to = (uint8_t)(ny * 9 + nx);
                    N_REV_MOVES[s][N_REV_CNT[s]].block = (uint8_t)(rly * 9 + rlx);
                    N_REV_CNT[s]++;
                }
            }
        }

        /* 象/相的走法及塞象眼 */
        B_CNT[s] = 0;
        if (on_own_side_y(y, C_RED) || on_own_side_y(y, C_BLACK)) {
            int side_here = (y >= 5) ? C_RED : C_BLACK;
            for (i = 0; i < 4; i++) {
                int nx = x + ED[i][0], ny = y + ED[i][1];
                if (nx >= 0 && nx < 9 && ny >= 0 && ny < 10 && on_own_side_y(ny, side_here)) {
                    int ex = x + ED[i][0] / 2, ey = y + ED[i][1] / 2;
                    B_MOVES[s][B_CNT[s]].to = (uint8_t)(ny * 9 + nx);
                    B_MOVES[s][B_CNT[s]].block = (uint8_t)(ey * 9 + ex);
                    B_CNT[s]++;
                }
            }
        }

        /* 士/仕 */
        A_CNT[s] = 0;
        if (in_palace_xy(x, y, C_RED) || in_palace_xy(x, y, C_BLACK)) {
            int side_here = (y >= 7) ? C_RED : C_BLACK;
            for (i = 0; i < 4; i++) {
                int nx = x + AD[i][0], ny = y + AD[i][1];
                if (in_palace_xy(nx, ny, side_here)) {
                    A_MOVES[s][A_CNT[s]++] = (uint8_t)(ny * 9 + nx);
                }
            }
        }

        /* 帅/将（含九宫步，飞将在生成和检测时单独处理） */
        K_CNT[s] = 0;
        if (in_palace_xy(x, y, C_RED) || in_palace_xy(x, y, C_BLACK)) {
            int side_here = (y >= 7) ? C_RED : C_BLACK;
            for (i = 0; i < 4; i++) {
                int nx = x + ORTHO[i][0], ny = y + ORTHO[i][1];
                if (in_palace_xy(nx, ny, side_here)) {
                    K_MOVES[s][K_CNT[s]++] = (uint8_t)(ny * 9 + nx);
                }
            }
        }

        /* 兵/卒 */
        for (c = 0; c < 2; c++) {
            int step = (c == C_RED) ? -1 : 1;
            int crossed = (c == C_RED) ? (y <= 4) : (y >= 5);
            P_CNT[c][s] = 0;
            if (y + step >= 0 && y + step < 10) {
                P_MOVES[c][s][P_CNT[c][s]++] = (uint8_t)((y + step) * 9 + x);
            }
            if (crossed) {
                if (x - 1 >= 0) P_MOVES[c][s][P_CNT[c][s]++] = (uint8_t)(y * 9 + x - 1);
                if (x + 1 < 9)  P_MOVES[c][s][P_CNT[c][s]++] = (uint8_t)(y * 9 + x + 1);
            }
        }
    }

    for (p = 0; p <= 14; p++) {
        for (s = 0; s < N_SQ; s++) {
            ZOB_PIECE[p][s] = splitmix64(&seed);
        }
    }
    ZOB_SIDE = splitmix64(&seed);

    for (d = 0; d < 64; d++) {
        for (m = 0; m < 64; m++) {
            if (d < 3 || m < 3) {
                LMR_TABLE[d][m] = 0;
            } else {
                int r = (int)(0.75 + log((double)d) * log((double)m) / 2.25);
                if (r < 0) r = 0;
                LMR_TABLE[d][m] = r;
            }
        }
    }
}

static uint8_t char_to_piece(char ch) {
    switch (ch) {
        case 'K': return 1;
        case 'A': return 2;
        case 'B': return 3;
        case 'N': return 4;
        case 'R': return 5;
        case 'C': return 6;
        case 'P': return 7;
        case 'k': return 8;
        case 'a': return 9;
        case 'b': return 10;
        case 'n': return 11;
        case 'r': return 12;
        case 'c': return 13;
        case 'p': return 14;
        default:  return 0;
    }
}

static int pos_from_board(Pos *pos, const char board[XQ_ROWS][XQ_COLS], char side) {
    int y, x, s;
    memset(pos, 0, sizeof(*pos));
    for (s = 0; s < N_SQ; s++) pos->piece_idx[s] = -1;
    pos->king_sq[0] = -1;
    pos->king_sq[1] = -1;
    pos->side = (side == 'r') ? C_RED : C_BLACK;

    for (y = 0; y < 10; y++) {
        for (x = 0; x < 9; x++) {
            uint8_t p = char_to_piece(board[y][x]);
            if (p != 0) {
                int c = P_COLOR[p];
                int t = P_TYPE[p];
                s = y * 9 + x;
                if (pos->piece_cnt[c] >= 16) return 0;
                pos->sq[s] = p;
                pos->piece_idx[s] = (int8_t)pos->piece_cnt[c];
                pos->pieces[c][pos->piece_cnt[c]++] = (uint8_t)s;
                pos->piece_type_cnt[c][t]++;
                pos->mat_mg[c] += PST_MG[p][s];
                pos->mat_eg[c] += PST_EG[p][s];
                pos->phase += PIECE_PHASE[t];
                pos->hash ^= ZOB_PIECE[p][s];
                if (t == PT_K) pos->king_sq[c] = s;
            }
        }
    }
    if (pos->king_sq[0] < 0 || pos->king_sq[1] < 0) return 0;
    if (pos->side == C_BLACK) pos->hash ^= ZOB_SIDE;
    pos->hist_ply = 0;
    pos->irrev_ply = 0;
    pos->rep_stack[0] = pos->hash;
    return 1;
}

static void make_move(Pos *pos, uint32_t m) {
    int from = M_FROM(m);
    int to = M_TO(m);
    uint8_t p = pos->sq[from];
    uint8_t cap = pos->sq[to];
    int us = pos->side;
    int them = us ^ 1;
    int pt = P_TYPE[p];
    UndoInfo *u = &pos->undo[pos->hist_ply];
    int idx;

    u->move = m;
    u->hash = pos->hash;
    u->irrev_ply = (int16_t)pos->irrev_ply;
    u->cap = cap;
    u->is_null = 0;

    if (cap != 0) {
        int c_idx = pos->piece_idx[to];
        int ct = P_TYPE[cap];
        int last_sq = pos->pieces[them][--pos->piece_cnt[them]];
        pos->pieces[them][c_idx] = (uint8_t)last_sq;
        pos->piece_idx[last_sq] = (int8_t)c_idx;
        pos->piece_type_cnt[them][ct]--;
        pos->mat_mg[them] -= PST_MG[cap][to];
        pos->mat_eg[them] -= PST_EG[cap][to];
        pos->phase -= PIECE_PHASE[ct];
        pos->hash ^= ZOB_PIECE[cap][to];
    }

    idx = pos->piece_idx[from];
    pos->pieces[us][idx] = (uint8_t)to;
    pos->piece_idx[to] = (int8_t)idx;
    pos->piece_idx[from] = -1;
    pos->sq[to] = p;
    pos->sq[from] = 0;
    if (pt == PT_K) pos->king_sq[us] = to;

    pos->mat_mg[us] += PST_MG[p][to] - PST_MG[p][from];
    pos->mat_eg[us] += PST_EG[p][to] - PST_EG[p][from];
    pos->hash ^= ZOB_PIECE[p][from] ^ ZOB_PIECE[p][to] ^ ZOB_SIDE;

    pos->side = them;
    pos->hist_ply++;
    if (cap != 0 || pt == PT_P) pos->irrev_ply = pos->hist_ply;
    pos->rep_stack[pos->hist_ply] = pos->hash;
}

static void unmake_move(Pos *pos) {
    UndoInfo *u;
    uint32_t m;
    int from, to, us, them, idx;
    uint8_t p, cap;

    pos->hist_ply--;
    u = &pos->undo[pos->hist_ply];
    m = u->move;
    from = M_FROM(m);
    to = M_TO(m);
    cap = u->cap;
    them = pos->side;
    us = them ^ 1;
    p = pos->sq[to];

    idx = pos->piece_idx[to];
    pos->pieces[us][idx] = (uint8_t)from;
    pos->piece_idx[from] = (int8_t)idx;
    pos->sq[from] = p;
    pos->sq[to] = cap;
    if (P_TYPE[p] == PT_K) pos->king_sq[us] = from;

    pos->mat_mg[us] += PST_MG[p][from] - PST_MG[p][to];
    pos->mat_eg[us] += PST_EG[p][from] - PST_EG[p][to];

    if (cap != 0) {
        int c_idx = pos->piece_cnt[them]++;
        int ct = P_TYPE[cap];
        pos->pieces[them][c_idx] = (uint8_t)to;
        pos->piece_idx[to] = (int8_t)c_idx;
        pos->piece_type_cnt[them][ct]++;
        pos->mat_mg[them] += PST_MG[cap][to];
        pos->mat_eg[them] += PST_EG[cap][to];
        pos->phase += PIECE_PHASE[ct];
    } else {
        pos->piece_idx[to] = -1;
    }

    pos->side = us;
    pos->hash = u->hash;
    pos->irrev_ply = u->irrev_ply;
}

static void make_null(Pos *pos) {
    UndoInfo *u = &pos->undo[pos->hist_ply];
    u->move = NULL_MOVE;
    u->hash = pos->hash;
    u->irrev_ply = (int16_t)pos->irrev_ply;
    u->cap = 0;
    u->is_null = 1;

    pos->hash ^= ZOB_SIDE;
    pos->side ^= 1;
    pos->hist_ply++;
    pos->irrev_ply = pos->hist_ply;
    pos->rep_stack[pos->hist_ply] = pos->hash;
}

static void unmake_null(Pos *pos) {
    UndoInfo *u;
    pos->hist_ply--;
    u = &pos->undo[pos->hist_ply];
    pos->side ^= 1;
    pos->hash = u->hash;
    pos->irrev_ply = u->irrev_ply;
}

static int pos_in_check(const Pos *pos, int side) {
    int ks = pos->king_sq[side];
    int kx, ky, opp = side ^ 1;
    uint8_t opp_r = (uint8_t)(opp ? 12 : 5);
    uint8_t opp_c = (uint8_t)(opp ? 13 : 6);
    uint8_t opp_n = (uint8_t)(opp ? 11 : 4);
    uint8_t opp_k = (uint8_t)(opp ? 8  : 1);
    int i, x, y, n;

    if (ks < 0) return 1;
    kx = X_OF[ks];
    ky = Y_OF[ks];

    /* 车、炮、飞将（四个正交方向） */
    /* 左 */
    {
        int screen = 0;
        for (x = kx - 1; x >= 0; x--) {
            uint8_t p = pos->sq[ky * 9 + x];
            if (p != 0) {
                if (!screen) {
                    if (p == opp_r) return 1;
                    screen = 1;
                } else {
                    if (p == opp_c) return 1;
                    break;
                }
            }
        }
    }
    /* 右 */
    {
        int screen = 0;
        for (x = kx + 1; x < 9; x++) {
            uint8_t p = pos->sq[ky * 9 + x];
            if (p != 0) {
                if (!screen) {
                    if (p == opp_r) return 1;
                    screen = 1;
                } else {
                    if (p == opp_c) return 1;
                    break;
                }
            }
        }
    }
    /* 上 */
    {
        int screen = 0;
        for (y = ky - 1; y >= 0; y--) {
            uint8_t p = pos->sq[y * 9 + kx];
            if (p != 0) {
                if (!screen) {
                    if (p == opp_r || p == opp_k) return 1;
                    screen = 1;
                } else {
                    if (p == opp_c) return 1;
                    break;
                }
            }
        }
    }
    /* 下 */
    {
        int screen = 0;
        for (y = ky + 1; y < 10; y++) {
            uint8_t p = pos->sq[y * 9 + kx];
            if (p != 0) {
                if (!screen) {
                    if (p == opp_r || p == opp_k) return 1;
                    screen = 1;
                } else {
                    if (p == opp_c) return 1;
                    break;
                }
            }
        }
    }

    /* 马 */
    n = N_REV_CNT[ks];
    for (i = 0; i < n; i++) {
        if (pos->sq[N_REV_MOVES[ks][i].to] == opp_n &&
            pos->sq[N_REV_MOVES[ks][i].block] == 0) {
            return 1;
        }
    }

    /* 兵 / 卒 */
    if (opp == C_RED) {
        if (ky + 1 < 10 && pos->sq[(ky + 1) * 9 + kx] == 7) return 1;
        if (ky <= 4) {
            if (kx > 0 && pos->sq[ky * 9 + kx - 1] == 7) return 1;
            if (kx < 8 && pos->sq[ky * 9 + kx + 1] == 7) return 1;
        }
    } else {
        if (ky - 1 >= 0 && pos->sq[(ky - 1) * 9 + kx] == 14) return 1;
        if (ky >= 5) {
            if (kx > 0 && pos->sq[ky * 9 + kx - 1] == 14) return 1;
            if (kx < 8 && pos->sq[ky * 9 + kx + 1] == 14) return 1;
        }
    }
    return 0;
}

static int is_repetition(const Pos *pos) {
    int i;
    uint64_t h = pos->hash;
    for (i = pos->hist_ply - 2; i >= pos->irrev_ply; i -= 2) {
        if (pos->rep_stack[i] == h) return 1;
    }
    return 0;
}

static int is_insufficient_material(const Pos *pos) {
    return (pos->piece_type_cnt[0][PT_R] == 0 &&
            pos->piece_type_cnt[0][PT_N] == 0 &&
            pos->piece_type_cnt[0][PT_C] == 0 &&
            pos->piece_type_cnt[0][PT_P] == 0 &&
            pos->piece_type_cnt[1][PT_R] == 0 &&
            pos->piece_type_cnt[1][PT_N] == 0 &&
            pos->piece_type_cnt[1][PT_C] == 0 &&
            pos->piece_type_cnt[1][PT_P] == 0);
}

/* 静态交换评估（SEE）专用：找攻击 target 的最廉价棋子 */
static int find_least_attacker(const Pos *pos, int target, int by_side, int *att_sq) {
    int tx = X_OF[target];
    int ty = Y_OF[target];
    int base = by_side ? 7 : 0;
    uint8_t pc_p = (uint8_t)(base + 7);
    uint8_t pc_a = (uint8_t)(base + 2);
    uint8_t pc_b = (uint8_t)(base + 3);
    uint8_t pc_n = (uint8_t)(base + 4);
    uint8_t pc_c = (uint8_t)(base + 6);
    uint8_t pc_r = (uint8_t)(base + 5);
    uint8_t pc_k = (uint8_t)(base + 1);
    int i, n, x, y, rook_sq = -1, cannon_sq = -1, king_sq = -1;

    /* 1. 兵 / 卒 */
    if (by_side == C_RED) {
        if (ty + 1 < 10 && pos->sq[(ty + 1) * 9 + tx] == pc_p) {
            *att_sq = (ty + 1) * 9 + tx;
            return PT_P;
        }
        if (ty <= 4) {
            if (tx > 0 && pos->sq[ty * 9 + tx - 1] == pc_p) { *att_sq = ty * 9 + tx - 1; return PT_P; }
            if (tx < 8 && pos->sq[ty * 9 + tx + 1] == pc_p) { *att_sq = ty * 9 + tx + 1; return PT_P; }
        }
    } else {
        if (ty - 1 >= 0 && pos->sq[(ty - 1) * 9 + tx] == pc_p) {
            *att_sq = (ty - 1) * 9 + tx;
            return PT_P;
        }
        if (ty >= 5) {
            if (tx > 0 && pos->sq[ty * 9 + tx - 1] == pc_p) { *att_sq = ty * 9 + tx - 1; return PT_P; }
            if (tx < 8 && pos->sq[ty * 9 + tx + 1] == pc_p) { *att_sq = ty * 9 + tx + 1; return PT_P; }
        }
    }

    /* 2. 士 / 仕 */
    if (in_palace_xy(tx, ty, by_side)) {
        n = A_CNT[target];
        for (i = 0; i < n; i++) {
            int s = A_MOVES[target][i];
            if (pos->sq[s] == pc_a) { *att_sq = s; return PT_A; }
        }
    }

    /* 3. 象 / 相 */
    if (on_own_side_y(ty, by_side)) {
        n = B_CNT[target];
        for (i = 0; i < n; i++) {
            int s = B_MOVES[target][i].to;
            if (pos->sq[s] == pc_b && pos->sq[B_MOVES[target][i].block] == 0) {
                *att_sq = s;
                return PT_B;
            }
        }
    }

    /* 4. 马 */
    n = N_REV_CNT[target];
    for (i = 0; i < n; i++) {
        int s = N_REV_MOVES[target][i].to;
        if (pos->sq[s] == pc_n && pos->sq[N_REV_MOVES[target][i].block] == 0) {
            *att_sq = s;
            return PT_N;
        }
    }

    /* 5. 一次扫描 4 个正交方向找 炮、车、将/帅 */
    for (i = 0; i < 4; i++) {
        int dx = ORTHO[i][0], dy = ORTHO[i][1];
        int screen = 0;
        x = tx + dx;
        y = ty + dy;
        while (x >= 0 && x < 9 && y >= 0 && y < 10) {
            int s = y * 9 + x;
            uint8_t p = pos->sq[s];
            if (p != 0) {
                if (!screen) {
                    if (p == pc_r && rook_sq < 0) rook_sq = s;
                    if (p == pc_k &&
                        ((abs(x - tx) + abs(y - ty) == 1 && in_palace_xy(tx, ty, by_side)) ||
                         (dx == 0 && target == pos->king_sq[by_side ^ 1]))) {
                        king_sq = s;
                    }
                    screen = 1;
                } else {
                    if (p == pc_c && cannon_sq < 0) cannon_sq = s;
                    break;
                }
            }
            x += dx;
            y += dy;
        }
    }

    if (cannon_sq >= 0) { *att_sq = cannon_sq; return PT_C; }
    if (rook_sq >= 0)   { *att_sq = rook_sq;   return PT_R; }
    if (king_sq >= 0)   { *att_sq = king_sq;   return PT_K; }
    return -1;
}

static int see_move(Pos *pos, uint32_t m) {
    int from = M_FROM(m);
    int to = M_TO(m);
    uint8_t cap = pos->sq[to];
    uint8_t att = pos->sq[from];
    int gain[24];
    int saved_sq[24];
    uint8_t saved_p[24];
    int n_saved = 0, d = 0, side = pos->side;
    int last_pt, i;

    if (cap == 0) return 0;

    gain[0] = SEE_VAL[P_TYPE[cap]];
    last_pt = P_TYPE[att];

    saved_sq[n_saved] = from; saved_p[n_saved] = att; n_saved++;
    saved_sq[n_saved] = to;   saved_p[n_saved] = cap; n_saved++;
    pos->sq[from] = 0;
    pos->sq[to] = att;

    while (d < 22) {
        int next_sq = -1;
        int next_pt;
        side ^= 1;
        if (last_pt == PT_K) break;
        next_pt = find_least_attacker(pos, to, side, &next_sq);
        if (next_pt < 0) break;

        d++;
        gain[d] = SEE_VAL[last_pt] - gain[d - 1];
        if (gain[d] < -2000 && SEE_VAL[last_pt] < 10000) break;

        saved_sq[n_saved] = next_sq;
        saved_p[n_saved] = pos->sq[next_sq];
        n_saved++;
        pos->sq[to] = pos->sq[next_sq];
        pos->sq[next_sq] = 0;
        last_pt = next_pt;
    }

    for (i = d; i >= 1; i--) {
        if (-gain[i - 1] < gain[i]) {
            gain[i - 1] = -gain[i];
        }
    }

    for (i = n_saved - 1; i >= 0; i--) {
        pos->sq[saved_sq[i]] = saved_p[i];
    }

    return gain[0];
}

/* 生成伪合法着法；captures_only != 0 时只生成吃子着法 */
static int gen_moves(const Pos *pos, uint32_t *moves, int captures_only) {
    int us = pos->side;
    int them = us ^ 1;
    int n_pcs = pos->piece_cnt[us];
    int i, j, cnt = 0;

    for (i = 0; i < n_pcs; i++) {
        int s = pos->pieces[us][i];
        uint8_t p = pos->sq[s];
        int pt = P_TYPE[p];

        if (pt == PT_R) {
            int sx = X_OF[s], sy = Y_OF[s], x, y;
            for (x = sx - 1; x >= 0; x--) {
                int to = sy * 9 + x;
                uint8_t dst = pos->sq[to];
                if (dst == 0) { if (!captures_only) moves[cnt++] = MK_MOVE(s, to, 0, p); }
                else { if (P_COLOR[dst] == them) moves[cnt++] = MK_MOVE(s, to, dst, p); break; }
            }
            for (x = sx + 1; x < 9; x++) {
                int to = sy * 9 + x;
                uint8_t dst = pos->sq[to];
                if (dst == 0) { if (!captures_only) moves[cnt++] = MK_MOVE(s, to, 0, p); }
                else { if (P_COLOR[dst] == them) moves[cnt++] = MK_MOVE(s, to, dst, p); break; }
            }
            for (y = sy - 1; y >= 0; y--) {
                int to = y * 9 + sx;
                uint8_t dst = pos->sq[to];
                if (dst == 0) { if (!captures_only) moves[cnt++] = MK_MOVE(s, to, 0, p); }
                else { if (P_COLOR[dst] == them) moves[cnt++] = MK_MOVE(s, to, dst, p); break; }
            }
            for (y = sy + 1; y < 10; y++) {
                int to = y * 9 + sx;
                uint8_t dst = pos->sq[to];
                if (dst == 0) { if (!captures_only) moves[cnt++] = MK_MOVE(s, to, 0, p); }
                else { if (P_COLOR[dst] == them) moves[cnt++] = MK_MOVE(s, to, dst, p); break; }
            }
        } else if (pt == PT_C) {
            int sx = X_OF[s], sy = Y_OF[s], x, y;
            {
                int jumped = 0;
                for (x = sx - 1; x >= 0; x--) {
                    int to = sy * 9 + x;
                    uint8_t dst = pos->sq[to];
                    if (!jumped) {
                        if (dst == 0) { if (!captures_only) moves[cnt++] = MK_MOVE(s, to, 0, p); }
                        else jumped = 1;
                    } else if (dst != 0) {
                        if (P_COLOR[dst] == them) moves[cnt++] = MK_MOVE(s, to, dst, p);
                        break;
                    }
                }
            }
            {
                int jumped = 0;
                for (x = sx + 1; x < 9; x++) {
                    int to = sy * 9 + x;
                    uint8_t dst = pos->sq[to];
                    if (!jumped) {
                        if (dst == 0) { if (!captures_only) moves[cnt++] = MK_MOVE(s, to, 0, p); }
                        else jumped = 1;
                    } else if (dst != 0) {
                        if (P_COLOR[dst] == them) moves[cnt++] = MK_MOVE(s, to, dst, p);
                        break;
                    }
                }
            }
            {
                int jumped = 0;
                for (y = sy - 1; y >= 0; y--) {
                    int to = y * 9 + sx;
                    uint8_t dst = pos->sq[to];
                    if (!jumped) {
                        if (dst == 0) { if (!captures_only) moves[cnt++] = MK_MOVE(s, to, 0, p); }
                        else jumped = 1;
                    } else if (dst != 0) {
                        if (P_COLOR[dst] == them) moves[cnt++] = MK_MOVE(s, to, dst, p);
                        break;
                    }
                }
            }
            {
                int jumped = 0;
                for (y = sy + 1; y < 10; y++) {
                    int to = y * 9 + sx;
                    uint8_t dst = pos->sq[to];
                    if (!jumped) {
                        if (dst == 0) { if (!captures_only) moves[cnt++] = MK_MOVE(s, to, 0, p); }
                        else jumped = 1;
                    } else if (dst != 0) {
                        if (P_COLOR[dst] == them) moves[cnt++] = MK_MOVE(s, to, dst, p);
                        break;
                    }
                }
            }
        } else if (pt == PT_N) {
            int nm = N_CNT[s];
            for (j = 0; j < nm; j++) {
                if (pos->sq[N_MOVES[s][j].block] == 0) {
                    int to = N_MOVES[s][j].to;
                    uint8_t dst = pos->sq[to];
                    if (dst == 0) {
                        if (!captures_only) moves[cnt++] = MK_MOVE(s, to, 0, p);
                    } else if (P_COLOR[dst] == them) {
                        moves[cnt++] = MK_MOVE(s, to, dst, p);
                    }
                }
            }
        } else if (pt == PT_P) {
            int pm = P_CNT[us][s];
            for (j = 0; j < pm; j++) {
                int to = P_MOVES[us][s][j];
                uint8_t dst = pos->sq[to];
                if (dst == 0) {
                    if (!captures_only) moves[cnt++] = MK_MOVE(s, to, 0, p);
                } else if (P_COLOR[dst] == them) {
                    moves[cnt++] = MK_MOVE(s, to, dst, p);
                }
            }
        } else if (pt == PT_B) {
            int bm = B_CNT[s];
            for (j = 0; j < bm; j++) {
                if (pos->sq[B_MOVES[s][j].block] == 0) {
                    int to = B_MOVES[s][j].to;
                    uint8_t dst = pos->sq[to];
                    if (dst == 0) {
                        if (!captures_only) moves[cnt++] = MK_MOVE(s, to, 0, p);
                    } else if (P_COLOR[dst] == them) {
                        moves[cnt++] = MK_MOVE(s, to, dst, p);
                    }
                }
            }
        } else if (pt == PT_A) {
            int am = A_CNT[s];
            for (j = 0; j < am; j++) {
                int to = A_MOVES[s][j];
                uint8_t dst = pos->sq[to];
                if (dst == 0) {
                    if (!captures_only) moves[cnt++] = MK_MOVE(s, to, 0, p);
                } else if (P_COLOR[dst] == them) {
                    moves[cnt++] = MK_MOVE(s, to, dst, p);
                }
            }
        } else if (pt == PT_K) {
            int km = K_CNT[s];
            for (j = 0; j < km; j++) {
                int to = K_MOVES[s][j];
                uint8_t dst = pos->sq[to];
                if (dst == 0) {
                    if (!captures_only) moves[cnt++] = MK_MOVE(s, to, 0, p);
                } else if (P_COLOR[dst] == them) {
                    moves[cnt++] = MK_MOVE(s, to, dst, p);
                }
            }
            /* 飞将 */
            {
                int opp_ks = pos->king_sq[them];
                if (opp_ks >= 0 && X_OF[s] == X_OF[opp_ks]) {
                    int x = X_OF[s];
                    int y1 = Y_OF[s], y2 = Y_OF[opp_ks];
                    int lo = y1 < y2 ? y1 + 1 : y2 + 1;
                    int hi = y1 < y2 ? y2 : y1;
                    int blocked = 0, y;
                    for (y = lo; y < hi; y++) {
                        if (pos->sq[y * 9 + x] != 0) { blocked = 1; break; }
                    }
                    if (!blocked) {
                        moves[cnt++] = MK_MOVE(s, opp_ks, pos->sq[opp_ks], p);
                    }
                }
            }
        }
    }
    return cnt;
}

static int is_pseudo_legal(const Pos *pos, uint32_t m) {
    int from, to, us, them;
    uint8_t p, dst;
    int pt, fx, fy, tx, ty;
    if (m == NULL_MOVE) return 0;
    from = M_FROM(m);
    to = M_TO(m);
    if (from < 0 || from >= N_SQ || to < 0 || to >= N_SQ || from == to) return 0;
    p = pos->sq[from];
    if (p == 0 || p != (uint8_t)M_PC(m)) return 0;
    us = pos->side;
    them = us ^ 1;
    if (P_COLOR[p] != us) return 0;
    dst = pos->sq[to];
    if (dst != (uint8_t)M_CAP(m)) return 0;
    if (dst != 0 && P_COLOR[dst] != them) return 0;

    pt = P_TYPE[p];
    fx = X_OF[from]; fy = Y_OF[from];
    tx = X_OF[to];   ty = Y_OF[to];

    if (pt == PT_R) {
        if (fx == tx) {
            int step = ty > fy ? 1 : -1, y;
            for (y = fy + step; y != ty; y += step)
                if (pos->sq[y * 9 + fx] != 0) return 0;
            return 1;
        }
        if (fy == ty) {
            int step = tx > fx ? 1 : -1, x;
            for (x = fx + step; x != tx; x += step)
                if (pos->sq[fy * 9 + x] != 0) return 0;
            return 1;
        }
        return 0;
    }
    if (pt == PT_C) {
        int mid = 0;
        if (fx == tx) {
            int step = ty > fy ? 1 : -1, y;
            for (y = fy + step; y != ty; y += step)
                if (pos->sq[y * 9 + fx] != 0) mid++;
        } else if (fy == ty) {
            int step = tx > fx ? 1 : -1, x;
            for (x = fx + step; x != tx; x += step)
                if (pos->sq[fy * 9 + x] != 0) mid++;
        } else {
            return 0;
        }
        return dst == 0 ? (mid == 0) : (mid == 1);
    }
    if (pt == PT_N) {
        int dx = tx - fx, dy = ty - fy;
        if ((abs(dx) == 2 && abs(dy) == 1) || (abs(dx) == 1 && abs(dy) == 2)) {
            int lx = abs(dx) == 2 ? fx + dx / 2 : fx;
            int ly = abs(dy) == 2 ? fy + dy / 2 : fy;
            return pos->sq[ly * 9 + lx] == 0;
        }
        return 0;
    }
    if (pt == PT_B) {
        int dx = tx - fx, dy = ty - fy;
        if (abs(dx) == 2 && abs(dy) == 2 && on_own_side_y(ty, us)) {
            return pos->sq[(fy + dy / 2) * 9 + (fx + dx / 2)] == 0;
        }
        return 0;
    }
    if (pt == PT_A) {
        return abs(tx - fx) == 1 && abs(ty - fy) == 1 && in_palace_xy(tx, ty, us);
    }
    if (pt == PT_K) {
        if (abs(tx - fx) + abs(ty - fy) == 1 && in_palace_xy(tx, ty, us)) return 1;
        if (fx == tx && dst == (uint8_t)(them ? 8 : 1)) {
            int step = ty > fy ? 1 : -1, y;
            for (y = fy + step; y != ty; y += step)
                if (pos->sq[y * 9 + fx] != 0) return 0;
            return 1;
        }
        return 0;
    }
    if (pt == PT_P) {
        int step = (us == C_RED) ? -1 : 1;
        int crossed = (us == C_RED) ? (fy <= 4) : (fy >= 5);
        if (tx == fx && ty == fy + step) return 1;
        if (crossed && ty == fy && abs(tx - fx) == 1) return 1;
        return 0;
    }
    return 0;
}

/* ==================== 评估函数 ==================== */

static int evaluate(const Pos *pos) {
    int mg[2], eg[2];
    int total_pieces = pos->piece_cnt[0] + pos->piece_cnt[1];
    int c, i, s, p;
    int pawn_on_file[2][9];
    int attack_w[2] = {0, 0};
    int attack_n[2] = {0, 0};

    if (is_insufficient_material(pos)) return 0;

    mg[0] = pos->mat_mg[0];
    mg[1] = pos->mat_mg[1];
    eg[0] = pos->mat_eg[0];
    eg[1] = pos->mat_eg[1];

    memset(pawn_on_file, 0, sizeof(pawn_on_file));
    for (c = 0; c < 2; c++) {
        for (i = 0; i < pos->piece_cnt[c]; i++) {
            s = pos->pieces[c][i];
            if (P_TYPE[pos->sq[s]] == PT_P) {
                pawn_on_file[c][X_OF[s]]++;
            }
        }
    }

    /* 兵力结构与子力协同 */
    for (c = 0; c < 2; c++) {
        int opp = c ^ 1;
        int opp_major = pos->piece_type_cnt[opp][PT_R] * 2 +
                        pos->piece_type_cnt[opp][PT_C] +
                        pos->piece_type_cnt[opp][PT_N];
        int na = pos->piece_type_cnt[c][PT_A];
        int nb = pos->piece_type_cnt[c][PT_B];
        int nr = pos->piece_type_cnt[c][PT_R];
        int nc = pos->piece_type_cnt[c][PT_C];
        int nn = pos->piece_type_cnt[c][PT_N];

        /* 炮随棋盘子数调整：满盘强、残盘弱 */
        if (nc > 0) {
            int cadj = (total_pieces - 16) * 2;
            if (cadj > 24) cadj = 24;
            if (cadj < -24) cadj = -24;
            mg[c] += nc * cadj;
        }
        /* 双车协同 */
        if (nr >= 2) {
            mg[c] += 28;
            eg[c] += 36;
        }
        /* 双炮开中局、双马残局 */
        if (nc >= 2 && total_pieces >= 20) {
            mg[c] += 14;
        }
        /* 双马残局与连环马 */
        if (nn >= 2) {
            int k1 = -1, k2 = -1;
            if (total_pieces <= 18) eg[c] += 16;
            for (i = 0; i < pos->piece_cnt[c]; i++) {
                int ks = pos->pieces[c][i];
                if (P_TYPE[pos->sq[ks]] == PT_N) {
                    if (k1 < 0) k1 = ks;
                    else { k2 = ks; break; }
                }
            }
            if (k1 >= 0 && k2 >= 0) {
                int j, linked = 0;
                for (j = 0; j < N_CNT[k1]; j++) {
                    if (N_MOVES[k1][j].to == (uint8_t)k2 && pos->sq[N_MOVES[k1][j].block] == 0) {
                        linked = 1;
                        break;
                    }
                }
                if (!linked) {
                    for (j = 0; j < N_CNT[k2]; j++) {
                        if (N_MOVES[k2][j].to == (uint8_t)k1 && pos->sq[N_MOVES[k2][j].block] == 0) {
                            linked = 1;
                            break;
                        }
                    }
                }
                if (linked) { mg[c] += 10; eg[c] += 10; }
            }
        }
        /* 士象全与缺士象惩罚 */
        if (opp_major >= 2) {
            if (na == 2) { mg[c] += 24; eg[c] += 30; }
            else if (na == 0) { mg[c] -= 36; eg[c] -= 42; }
            if (nb == 2) { mg[c] += 18; eg[c] += 26; }
            else if (nb == 0) { mg[c] -= 22; eg[c] -= 28; }
            if (na == 2 && nb == 2) { mg[c] += 18; eg[c] += 14; }
        } else if (opp_major == 1) {
            if (na == 2) { eg[c] += 14; }
            if (nb == 2) { eg[c] += 10; }
        }
        /* 对方缺士象有利于我方马/车 */
        if (nn > 0 && pos->piece_type_cnt[opp][PT_A] == 0) {
            mg[c] += 16;
            eg[c] += 24;
        }
        if (nr > 0 && pos->piece_type_cnt[opp][PT_B] == 0) {
            eg[c] += 16;
        }
        /* 中士/中象固守加成 */
        if (na == 2) {
            int center_a = (c == C_RED) ? (8 * 9 + 4) : (1 * 9 + 4);
            if (pos->sq[center_a] == (uint8_t)(c ? 9 : 2)) {
                mg[c] += 12;
                eg[c] += 8;
            }
        }
        if (nb == 2) {
            int center_b = (c == C_RED) ? (7 * 9 + 4) : (2 * 9 + 4);
            if (pos->sq[center_b] == (uint8_t)(c ? 10 : 3)) {
                mg[c] += 10;
                eg[c] += 6;
            }
        }
    }

    /* 逐子动态评估：机动性、空头/当头炮、开放线车、连兵、攻王 */
    for (c = 0; c < 2; c++) {
        int opp = c ^ 1;
        int okx = X_OF[pos->king_sq[opp]];
        int oky = Y_OF[pos->king_sq[opp]];

        for (i = 0; i < pos->piece_cnt[c]; i++) {
            s = pos->pieces[c][i];
            p = pos->sq[s];
            int pt = P_TYPE[p];
            int x = X_OF[s], y = Y_OF[s];

            if (pt == PT_R) {
                int mob = 0, tx, ty;
                for (tx = x - 1; tx >= 0; tx--) {
                    uint8_t d = pos->sq[y * 9 + tx];
                    if (d == 0) mob++;
                    else { if (P_COLOR[d] == opp) mob++; break; }
                }
                for (tx = x + 1; tx < 9; tx++) {
                    uint8_t d = pos->sq[y * 9 + tx];
                    if (d == 0) mob++;
                    else { if (P_COLOR[d] == opp) mob++; break; }
                }
                for (ty = y - 1; ty >= 0; ty--) {
                    uint8_t d = pos->sq[ty * 9 + x];
                    if (d == 0) mob++;
                    else { if (P_COLOR[d] == opp) mob++; break; }
                }
                for (ty = y + 1; ty < 10; ty++) {
                    uint8_t d = pos->sq[ty * 9 + x];
                    if (d == 0) mob++;
                    else { if (P_COLOR[d] == opp) mob++; break; }
                }
                mg[c] += (mob - 6) * 4;
                eg[c] += (mob - 6) * 3;

                /* 开放线/半开放线 */
                if (pawn_on_file[c][x] == 0) {
                    mg[c] += 8;
                    eg[c] += 6;
                    if (pawn_on_file[opp][x] == 0) {
                        mg[c] += 6;
                        eg[c] += 4;
                    }
                }
                /* 车控对方将线/九宫周边 */
                if (x == okx || y == oky) {
                    mg[c] += 10;
                    attack_w[c] += 3;
                    attack_n[c]++;
                } else if (abs(x - okx) <= 2 && abs(y - oky) <= 3) {
                    attack_w[c] += 3;
                    attack_n[c]++;
                }
            } else if (pt == PT_N) {
                int j, nm = N_CNT[s], mob = 0;
                for (j = 0; j < nm; j++) {
                    if (pos->sq[N_MOVES[s][j].block] == 0) {
                        uint8_t d = pos->sq[N_MOVES[s][j].to];
                        if (d == 0 || P_COLOR[d] == opp) mob++;
                    }
                }
                if (mob == 0) { mg[c] -= 26; eg[c] -= 22; }
                else if (mob == 1) { mg[c] -= 12; eg[c] -= 10; }
                else { mg[c] += (mob - 3) * 5; eg[c] += (mob - 3) * 5; }

                if (abs(x - okx) <= 3 && abs(y - oky) <= 3) {
                    attack_w[c] += 2;
                    attack_n[c]++;
                }
            } else if (pt == PT_C) {
                int mob = 0, tx, ty;
                for (tx = x - 1; tx >= 0 && pos->sq[y * 9 + tx] == 0; tx--) mob++;
                for (tx = x + 1; tx < 9  && pos->sq[y * 9 + tx] == 0; tx++) mob++;
                for (ty = y - 1; ty >= 0 && pos->sq[ty * 9 + x] == 0; ty--) mob++;
                for (ty = y + 1; ty < 10 && pos->sq[ty * 9 + x] == 0; ty++) mob++;
                mg[c] += (mob - 5) * 2;
                eg[c] += (mob - 5);

                /* 当头炮 / 空头炮 / 沉底炮威胁 */
                if (x == okx) {
                    int lo = y < oky ? y + 1 : oky + 1;
                    int hi = y < oky ? oky : y;
                    int between = 0;
                    int bt;
                    for (bt = lo; bt < hi; bt++) {
                        if (pos->sq[bt * 9 + x] != 0) between++;
                    }
                    if (between == 0) {
                        /* 空头炮！ */
                        mg[c] += 60;
                        eg[c] += 36;
                        attack_w[c] += 4;
                        attack_n[c]++;
                    } else if (between == 1) {
                        /* 当头炮 */
                        mg[c] += 22;
                        eg[c] += 10;
                        attack_w[c] += 2;
                        attack_n[c]++;
                    }
                } else if (y == oky) {
                    int lo = x < okx ? x + 1 : okx + 1;
                    int hi = x < okx ? okx : x;
                    int between = 0, bx;
                    for (bx = lo; bx < hi; bx++) {
                        if (pos->sq[y * 9 + bx] != 0) between++;
                    }
                    if (between == 0) {
                        mg[c] += 24;
                        attack_w[c] += 2;
                        attack_n[c]++;
                    } else if (between == 1) {
                        mg[c] += 12;
                        attack_w[c] += 1;
                        attack_n[c]++;
                    }
                }
            } else if (pt == PT_P) {
                int crossed = (c == C_RED) ? (y <= 4) : (y >= 5);
                if (crossed) {
                    /* 横向连兵/联卒 */
                    if (x + 1 < 9 && pos->sq[y * 9 + x + 1] == (uint8_t)p) {
                        mg[c] += 18;
                        eg[c] += 30;
                    }
                    if (abs(x - okx) <= 2 && abs(y - oky) <= 2) {
                        attack_w[c] += 1;
                        attack_n[c]++;
                    }
                }
            }
        }
    }

    /* 王安全：多个攻王棋子叠加惩罚，缺士象更加脆弱 */
    for (c = 0; c < 2; c++) {
        int opp = c ^ 1;
        if (attack_n[opp] >= 2) {
            int vuln = 10 + (2 - pos->piece_type_cnt[c][PT_A]) * 5 +
                       (2 - pos->piece_type_cnt[c][PT_B]) * 3;
            int ks = pos->king_sq[c];
            int home_ks = (c == C_RED) ? (9 * 9 + 4) : 4;
            int pen;
            if (ks != home_ks) vuln += 4;
            pen = attack_w[opp] * vuln / 4;
            if (pen > 180) pen = 180;
            mg[c] -= pen;
            eg[c] -= pen / 2;
        }
    }

    /* 渐进插值（Tapered Eval） */
    {
        int phase = pos->phase;
        int mg_score, eg_score, score;
        if (phase > MAX_PHASE) phase = MAX_PHASE;
        mg_score = mg[pos->side] - mg[pos->side ^ 1];
        eg_score = eg[pos->side] - eg[pos->side ^ 1];
        /* 先手行棋优势 */
        mg_score += 12;
        eg_score += 8;
        score = (mg_score * phase + eg_score * (MAX_PHASE - phase)) / MAX_PHASE;
        return score;
    }
}

/* ==================== 置换表 ==================== */

static void tt_store(uint64_t key, int depth, int score, uint8_t bound, uint32_t move, int ply) {
    TTEntry *e = &tt[key & TT_MASK];
    int existing_depth = e->depth;
    uint8_t existing_age = (uint8_t)(e->flags >> 2);
    uint8_t existing_bound = (uint8_t)(e->flags & 3U);

    if (score > MATE_SCORE - 200) score += ply;
    else if (score < -MATE_SCORE + 200) score -= ply;

    if (score > INF_SCORE - 1) score = INF_SCORE - 1;
    if (score < -INF_SCORE + 1) score = -INF_SCORE + 1;

    if (e->key == 0 ||
        existing_age != tt_age ||
        (e->key == key && (bound == TT_EXACT || depth >= existing_depth - 1 || existing_bound != TT_EXACT)) ||
        (e->key != key && depth >= existing_depth - 2)) {
        int same_key = (e->key == key);
        e->key = key;
        if (move != NULL_MOVE || !same_key) e->move = move;
        e->score = (int16_t)score;
        e->depth = (int8_t)depth;
        e->flags = (uint8_t)((tt_age << 2) | (bound & 3U));
    }
}

static int tt_probe(uint64_t key, int depth, int alpha, int beta, int ply,
                    uint32_t *tt_move, int *out_score) {
    TTEntry *e = &tt[key & TT_MASK];
    *tt_move = NULL_MOVE;
    if (e->key != key) return 0;

    *tt_move = e->move;
    if (e->depth >= depth) {
        int score = e->score;
        uint8_t bound = (uint8_t)(e->flags & 3U);
        if (score > MATE_SCORE - 200) score -= ply;
        else if (score < -MATE_SCORE + 200) score += ply;

        if (bound == TT_EXACT) { *out_score = score; return 1; }
        if (bound == TT_ALPHA && score <= alpha) { *out_score = alpha; return 1; }
        if (bound == TT_BETA && score >= beta) { *out_score = beta; return 1; }
    }
    return 0;
}

/* ==================== 搜索 ==================== */

static int should_stop(void) {
    if (search_abort) return 1;
    if (check_time_enabled && (nodes & 1023ULL) == 0ULL) {
        if (now_us() - start_time_us >= hard_limit_us) {
            search_abort = 1;
            return 1;
        }
    }
    return 0;
}

static int mvv_lva(uint32_t m) {
    uint8_t cap = (uint8_t)M_CAP(m);
    uint8_t pc = (uint8_t)M_PC(m);
    if (cap == 0) return 0;
    return SEE_VAL[P_TYPE[cap]] * 16 - SEE_VAL[P_TYPE[pc]];
}

static void pick_best(uint32_t *moves, int *scores, int n, int idx) {
    int best_i = idx;
    int best_s = scores[idx];
    int i;
    for (i = idx + 1; i < n; i++) {
        if (scores[i] > best_s) {
            best_s = scores[i];
            best_i = i;
        }
    }
    if (best_i != idx) {
        uint32_t tm = moves[idx];
        int ts = scores[idx];
        moves[idx] = moves[best_i];
        scores[idx] = scores[best_i];
        moves[best_i] = tm;
        scores[best_i] = ts;
    }
}

static void update_history(int side, uint32_t m, int bonus) {
    int f = M_FROM(m);
    int t = M_TO(m);
    int32_t *h = &history_tbl[side][f][t];
    int clamped = bonus;
    if (clamped > 400) clamped = 400;
    if (clamped < -400) clamped = -400;
    *h += clamped - (*h) * abs(clamped) / 32000;
}

static int qsearch(Pos *pos, int alpha, int beta, int ply) {
    int in_chk, stand_pat = -INF_SCORE;
    uint32_t moves[MAX_MOVES];
    int scores[MAX_MOVES];
    int n, i, legal = 0;

    if (should_stop()) return 0;
    nodes++;

    if (ply > 0 && is_repetition(pos)) {
        return (pos->side == root_side_g) ? -contempt_g : contempt_g;
    }
    if (is_insufficient_material(pos)) return 0;
    if (ply >= MAX_PLY + 16 || pos->hist_ply >= MAX_HIST - 2) return evaluate(pos);

    in_chk = pos_in_check(pos, pos->side);
    if (!in_chk) {
        stand_pat = evaluate(pos);
        if (stand_pat >= beta) return stand_pat;
        if (stand_pat > alpha) alpha = stand_pat;
        if (stand_pat + 960 + 250 < alpha && abs(alpha) < MATE_SCORE - 200) return alpha;
    }

    n = gen_moves(pos, moves, !in_chk);
    for (i = 0; i < n; i++) {
        uint32_t m = moves[i];
        if (M_CAP(m) != 0) {
            scores[i] = 100000 + mvv_lva(m);
        } else {
            scores[i] = history_tbl[pos->side][M_FROM(m)][M_TO(m)];
        }
    }

    for (i = 0; i < n; i++) {
        uint32_t m;
        int score;
        pick_best(moves, scores, n, i);
        m = moves[i];

        if (!in_chk) {
            int cap_val = SEE_VAL[P_TYPE[M_CAP(m)]];
            if (abs(alpha) < MATE_SCORE - 200 && stand_pat + cap_val + 250 < alpha) continue;
            if (SEE_VAL[P_TYPE[M_PC(m)]] > cap_val && see_move(pos, m) < 0) continue;
        }

        make_move(pos, m);
        if (pos_in_check(pos, pos->side ^ 1)) {
            unmake_move(pos);
            continue;
        }
        legal++;
        score = -qsearch(pos, -beta, -alpha, ply + 1);
        unmake_move(pos);

        if (search_abort) return 0;
        if (score >= beta) return beta;
        if (score > alpha) alpha = score;
    }

    if (in_chk && legal == 0) {
        return -MATE_SCORE + ply;
    }
    return alpha;
}

static int negamax(Pos *pos, int depth, int alpha, int beta, int ply, int allow_null) {
    int orig_alpha = alpha;
    int pv_node = (beta - alpha > 1);
    int in_chk;
    int static_eval = -INF_SCORE;
    uint32_t tt_move = NULL_MOVE;
    int tt_score = 0;
    uint32_t moves[MAX_MOVES];
    int scores[MAX_MOVES];
    uint32_t quiets_tried[MAX_MOVES];
    int n_quiets = 0;
    int n, i, legal = 0;
    uint32_t best_move = NULL_MOVE;
    int best_score = -INF_SCORE;
    uint32_t prev_move = (pos->hist_ply > 0 && !pos->undo[pos->hist_ply - 1].is_null)
                         ? pos->undo[pos->hist_ply - 1].move : NULL_MOVE;
    uint32_t cm = (prev_move != NULL_MOVE) ? counter_move[M_PC(prev_move)][M_TO(prev_move)] : NULL_MOVE;
    uint32_t k0 = (ply < MAX_PLY) ? killers[ply][0] : NULL_MOVE;
    uint32_t k1 = (ply < MAX_PLY) ? killers[ply][1] : NULL_MOVE;
    int us = pos->side;

    if (should_stop()) return 0;

    if (ply > 0 && is_repetition(pos)) {
        return (us == root_side_g) ? -contempt_g : contempt_g;
    }
    if (is_insufficient_material(pos)) return 0;
    if (ply >= MAX_PLY - 2 || pos->hist_ply >= MAX_HIST - 2) return evaluate(pos);

    in_chk = pos_in_check(pos, us);
    if (in_chk && ply < 20 && ply < MAX_PLY - 6) depth++;

    if (depth <= 0) return qsearch(pos, alpha, beta, ply);

    nodes++;

    /* 置换表探测 */
    if (tt_probe(pos->hash, depth, alpha, beta, ply, &tt_move, &tt_score)) {
        if (!pv_node && ply > 0) return tt_score;
    }
    if (tt_move != NULL_MOVE && !is_pseudo_legal(pos, tt_move)) tt_move = NULL_MOVE;

    if (!in_chk) {
        static_eval = evaluate(pos);
    }

    /* 非 PV 节点裁剪 */
    if (!pv_node && !in_chk && abs(beta) < MATE_SCORE - 200 && ply > 0) {
        /* 反向静态空步裁剪（Reverse Futility Pruning） */
        if (depth <= 4 && static_eval - 115 * depth >= beta) {
            return static_eval;
        }
        /* Razoring */
        if (depth <= 2 && static_eval + (depth == 1 ? 260 : 460) < alpha) {
            int rscore = qsearch(pos, alpha, beta, ply);
            if (search_abort) return 0;
            if (rscore < alpha) return rscore;
        }
        /* 空步裁剪（Null-Move Pruning） */
        if (allow_null && depth >= 3 && static_eval >= beta) {
            int has_non_pawn = (pos->piece_type_cnt[us][PT_R] >= 1 ||
                                pos->piece_type_cnt[us][PT_N] + pos->piece_type_cnt[us][PT_C] >= 2);
            if (has_non_pawn) {
                int r = 2 + (depth >= 6 ? 1 : 0);
                int excess = (static_eval - beta) / 250;
                int nscore;
                if (excess > 2) excess = 2;
                r += excess;
                make_null(pos);
                nscore = -negamax(pos, depth - 1 - r, -beta, -beta + 1, ply + 1, 0);
                unmake_null(pos);
                if (search_abort) return 0;
                if (nscore >= beta) {
                    if (nscore > MATE_SCORE - 200) nscore = beta;
                    return nscore;
                }
            }
        }
    }

    /* 生成并给着法评分 */
    n = gen_moves(pos, moves, 0);
    for (i = 0; i < n; i++) {
        uint32_t m = moves[i];
        if (m == tt_move) {
            scores[i] = 1000000;
        } else if (M_CAP(m) != 0) {
            int av = SEE_VAL[P_TYPE[M_PC(m)]];
            int vv = SEE_VAL[P_TYPE[M_CAP(m)]];
            if (vv >= av) {
                scores[i] = 500000 + mvv_lva(m);
            } else {
                int s = see_move(pos, m);
                if (s >= 0) scores[i] = 500000 + s * 16 + mvv_lva(m);
                else scores[i] = -50000 + s;
            }
        } else if (m == k0) {
            scores[i] = 400000;
        } else if (m == k1) {
            scores[i] = 390000;
        } else if (m == cm) {
            scores[i] = 380000;
        } else {
            scores[i] = history_tbl[us][M_FROM(m)][M_TO(m)];
        }
    }

    for (i = 0; i < n; i++) {
        uint32_t m;
        int is_cap, gives_chk, score, move_score;
        int do_lmr = 0, red = 0;

        pick_best(moves, scores, n, i);
        m = moves[i];
        move_score = scores[i];
        is_cap = (M_CAP(m) != 0);

        /* 检查合法性 */
        make_move(pos, m);
        if (pos_in_check(pos, us)) {
            unmake_move(pos);
            continue;
        }
        gives_chk = pos_in_check(pos, us ^ 1);

        /* 静态裁剪 / 晚着裁剪（不剪将军着法，且须已有合法着法避免误判困毙） */
        if (!pv_node && !in_chk && !gives_chk && legal > 0 && !is_cap &&
            m != tt_move && m != k0 && m != k1 && m != cm &&
            best_score > -MATE_SCORE + 200) {
            if (depth <= 2 && legal >= (depth == 1 ? 10 : 18)) {
                unmake_move(pos);
                continue;
            }
            if (depth <= 3 && static_eval + 130 * depth + 100 <= alpha) {
                unmake_move(pos);
                continue;
            }
        }
        legal++;

        if (legal == 1) {
            score = -negamax(pos, depth - 1, -beta, -alpha, ply + 1, 1);
        } else {
            /* 晚着缩减 LMR */
            if (depth >= 3 && legal >= (pv_node ? 5 : 4) &&
                !in_chk && !gives_chk && !is_cap &&
                m != tt_move && m != k0 && m != k1 && m != cm) {
                int dd = depth < 63 ? depth : 63;
                int mm = legal < 63 ? legal : 63;
                red = LMR_TABLE[dd][mm];
                if (pv_node) red--;
                if (move_score > 4000) red--;
                if (red < 0) red = 0;
                if (depth - 1 - red < 1) red = depth - 2;
                if (red < 0) red = 0;
                if (red > 0) do_lmr = 1;
            }

            if (do_lmr) {
                score = -negamax(pos, depth - 1 - red, -alpha - 1, -alpha, ply + 1, 1);
            } else {
                score = alpha + 1;
            }

            if (!search_abort && score > alpha) {
                score = -negamax(pos, depth - 1, -alpha - 1, -alpha, ply + 1, 1);
                if (!search_abort && pv_node && score > alpha && score < beta) {
                    score = -negamax(pos, depth - 1, -beta, -alpha, ply + 1, 1);
                }
            }
        }

        unmake_move(pos);
        if (search_abort) return 0;

        if (score > best_score) {
            best_score = score;
            best_move = m;
        }
        if (score > alpha) {
            alpha = score;
            if (alpha >= beta) {
                if (!is_cap) {
                    int bonus = depth * depth;
                    if (ply < MAX_PLY && killers[ply][0] != m) {
                        killers[ply][1] = killers[ply][0];
                        killers[ply][0] = m;
                    }
                    if (prev_move != NULL_MOVE) {
                        counter_move[M_PC(prev_move)][M_TO(prev_move)] = m;
                    }
                    update_history(us, m, bonus);
                    {
                        int q;
                        for (q = 0; q < n_quiets; q++) {
                            update_history(us, quiets_tried[q], -bonus);
                        }
                    }
                }
                break;
            }
        }

        if (!is_cap && n_quiets < MAX_MOVES) {
            quiets_tried[n_quiets++] = m;
        }
    }

    if (legal == 0) {
        /* 象棋规则：无合法着法（将死或困毙）均为负 */
        return -MATE_SCORE + ply;
    }

    {
        uint8_t bound = (best_score <= orig_alpha) ? TT_ALPHA :
                        (best_score >= beta) ? TT_BETA : TT_EXACT;
        tt_store(pos->hash, depth, best_score, bound, best_move, ply);
    }
    return best_score;
}

static int root_search(Pos *pos, uint32_t *root_moves, int root_cnt,
                       int depth, int alpha, int beta,
                       uint32_t *out_best, int *out_score) {
    int scores[MAX_MOVES];
    int i;
    int orig_alpha = alpha;
    int best_score = -INF_SCORE;
    uint32_t best_move = root_moves[0];
    uint32_t tt_move = NULL_MOVE;
    int dummy = 0;
    int us = pos->side;

    tt_probe(pos->hash, 0, -INF_SCORE, INF_SCORE, 0, &tt_move, &dummy);

    for (i = 0; i < root_cnt; i++) {
        uint32_t m = root_moves[i];
        if (m == *out_best) {
            scores[i] = 2000000;
        } else if (m == tt_move) {
            scores[i] = 1500000;
        } else if (M_CAP(m) != 0) {
            scores[i] = 500000 + mvv_lva(m);
        } else {
            scores[i] = history_tbl[us][M_FROM(m)][M_TO(m)];
        }
    }

    for (i = 0; i < root_cnt; i++) {
        uint32_t m;
        int score;
        pick_best(root_moves, scores, root_cnt, i);
        m = root_moves[i];

        make_move(pos, m);
        if (i == 0) {
            score = -negamax(pos, depth - 1, -beta, -alpha, 1, 1);
        } else {
            score = -negamax(pos, depth - 1, -alpha - 1, -alpha, 1, 1);
            if (!search_abort && score > alpha && score < beta) {
                score = -negamax(pos, depth - 1, -beta, -alpha, 1, 1);
            }
        }
        unmake_move(pos);

        if (search_abort) return 0;

        if (score > best_score) {
            best_score = score;
            best_move = m;
        }
        if (score > alpha) {
            alpha = score;
            if (alpha >= beta) {
                break;
            }
        }
    }

    *out_best = best_move;
    *out_score = best_score;
    {
        uint8_t bound = (best_score <= orig_alpha) ? TT_ALPHA :
                        (best_score >= beta) ? TT_BETA : TT_EXACT;
        tt_store(pos->hash, depth, best_score, bound, best_move, 0);
    }
    return 1;
}

static int find_matching_xq_move(const XqMove *legal, int n, uint32_t m) {
    int fx = X_OF[M_FROM(m)];
    int fy = Y_OF[M_FROM(m)];
    int tx = X_OF[M_TO(m)];
    int ty = Y_OF[M_TO(m)];
    int i;
    for (i = 0; i < n; i++) {
        if (legal[i].fx == fx && legal[i].fy == fy &&
            legal[i].tx == tx && legal[i].ty == ty) {
            return i;
        }
    }
    return -1;
}

int choose_move(const char board[10][9], char side, int time_ms, int out[4]) {
    XqMove legal[MAX_MOVES];
    int n_legal;
    Pos pos;
    uint32_t root_moves[MAX_MOVES];
    int n_root = 0;
    uint32_t best_move = NULL_MOVE;
    int best_score = 0;
    int prev_score = 0;
    int depth, i, match;
    int stable_iters = 0;

    if (!board || !out || (side != 'r' && side != 'b')) return 0;

    init_tables();

    n_legal = xq_legal_moves(board, side, legal, MAX_MOVES);
    if (n_legal <= 0) return 0;

    /* 只有唯一合法着法时直接返回 */
    if (n_legal == 1) {
        out[0] = legal[0].fx;
        out[1] = legal[0].fy;
        out[2] = legal[0].tx;
        out[3] = legal[0].ty;
        return 1;
    }

    if (!pos_from_board(&pos, board, side)) {
        out[0] = legal[0].fx;
        out[1] = legal[0].fy;
        out[2] = legal[0].tx;
        out[3] = legal[0].ty;
        return 1;
    }

    for (i = 0; i < n_legal; i++) {
        int f = legal[i].fy * 9 + legal[i].fx;
        int t = legal[i].ty * 9 + legal[i].tx;
        root_moves[n_root++] = MK_MOVE(f, t, pos.sq[t], pos.sq[f]);
    }
    best_move = root_moves[0];

    /* 老化置换表与历史表，清空杀手着法 */
    tt_age = (uint8_t)((tt_age + 1U) & 0x3FU);
    memset(killers, 0, sizeof(killers));
    memset(counter_move, 0, sizeof(counter_move));
    {
        int c, f, t;
        for (c = 0; c < 2; c++)
            for (f = 0; f < N_SQ; f++)
                for (t = 0; t < N_SQ; t++)
                    history_tbl[c][f][t] /= 4;
    }

    /* 动态轻度蔑视因子：优势方避免重复成和，劣势方接受重复 */
    root_side_g = pos.side;
    {
        int re = evaluate(&pos);
        if (re > 120) contempt_g = 24;
        else if (re < -120) contempt_g = -24;
        else contempt_g = 0;
    }

    /* 时间预算：严格控制在 time_ms 的 70% 以内，预留充足安全冗余 */
    start_time_us = now_us();
    if (time_ms <= 20) {
        hard_limit_us = 5000;
        soft_limit_us = 3000;
    } else if (time_ms <= 80) {
        hard_limit_us = (int64_t)(time_ms * 70 / 100) * 1000LL;
        if (hard_limit_us < 5000) hard_limit_us = 5000;
        soft_limit_us = (int64_t)(time_ms * 42 / 100) * 1000LL;
    } else {
        hard_limit_us = (int64_t)(time_ms * 70 / 100) * 1000LL;
        soft_limit_us = (int64_t)(time_ms * 40 / 100) * 1000LL;
    }

    nodes = 0;
    search_abort = 0;
    check_time_enabled = 0; /* 第 1 层始终完整跑完 */

    for (depth = 1; depth <= MAX_PLY - 4; depth++) {
        uint32_t iter_best = best_move;
        int iter_score = 0;
        int ok;

        if (depth >= 2) check_time_enabled = 1;

        if (depth >= 5 && abs(prev_score) < MATE_SCORE - 200) {
            int delta = 35;
            int alpha = prev_score - delta;
            int beta = prev_score + delta;
            while (1) {
                int orig_a = alpha, orig_b = beta;
                ok = root_search(&pos, root_moves, n_root, depth, alpha, beta, &iter_best, &iter_score);
                if (!ok) break;
                if (iter_score <= orig_a && alpha > -INF_SCORE) {
                    delta *= 2;
                    alpha = (delta >= 500) ? -INF_SCORE : (prev_score - delta);
                    beta = (delta >= 500) ? INF_SCORE : (prev_score + delta / 2);
                } else if (iter_score >= orig_b && beta < INF_SCORE) {
                    delta *= 2;
                    alpha = (delta >= 500) ? -INF_SCORE : (prev_score - delta / 2);
                    beta = (delta >= 500) ? INF_SCORE : (prev_score + delta);
                } else {
                    break;
                }
            }
        } else {
            ok = root_search(&pos, root_moves, n_root, depth, -INF_SCORE, INF_SCORE, &iter_best, &iter_score);
        }

        if (!ok || search_abort) break;

        if (iter_best == best_move) stable_iters++;
        else stable_iters = 0;

        best_move = iter_best;
        best_score = iter_score;
        prev_score = iter_score;

        if (depth >= 4 && abs(best_score) >= MATE_SCORE - depth - 2) {
            break;
        }
        {
            int64_t elapsed = now_us() - start_time_us;
            int64_t soft = (stable_iters >= 2) ? soft_limit_us : (soft_limit_us * 5 / 4);
            if (soft > hard_limit_us * 85 / 100) soft = hard_limit_us * 85 / 100;
            if (elapsed >= soft) break;
        }
    }

    match = find_matching_xq_move(legal, n_legal, best_move);
    if (match < 0) match = 0;

    out[0] = legal[match].fx;
    out[1] = legal[match].fy;
    out[2] = legal[match].tx;
    out[3] = legal[match].ty;
    return 1;
}
