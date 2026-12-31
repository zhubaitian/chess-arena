#include "engine_api.h"
#include "rules_c.h"

#include <stdint.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------------ */
/* Constants                                                           */
/* ------------------------------------------------------------------ */

#define MAX_PLY      96
#define MAX_DEPTH    64
#define INF_SCORE    32000
#define MATE_SCORE   30000
#define MATE_BOUND   29000

#define TT_BITS      18
#define TT_SIZE      (1u << TT_BITS)
#define TT_MASK      (TT_SIZE - 1u)

/* ------------------------------------------------------------------ */
/* Piece / board helpers                                               */
/* ------------------------------------------------------------------ */

static const int PIECE_VAL[7] = {
    20000, /* K */
    200,   /* A */
    200,   /* B */
    400,   /* N */
    900,   /* R */
    450,   /* C */
    100    /* P */
};

/* Piece-square tables from Red's point of view.
   y = 0 is the top (Black home side), y = 9 is Red's home rank. */
static const int PST[7][10][9] = {
    { /* K */
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,1,5,1,0,0,0},
        {0,0,0,3,8,3,0,0,0},
        {0,0,0,5,10,5,0,0,0}
    },
    { /* A */
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,2,0,2,0,0,0},
        {0,0,0,0,5,0,0,0,0},
        {0,0,0,2,0,2,0,0,0}
    },
    { /* B */
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,4,0,0,0,4,0,0},
        {0,0,0,0,0,0,0,0,0},
        {2,0,0,0,10,0,0,0,2},
        {0,0,0,0,0,0,0,0,0},
        {0,0,4,0,0,0,4,0,0}
    },
    { /* N */
        {4,8,16,12,4,12,16,8,4},
        {4,10,28,16,8,16,28,10,4},
        {12,14,16,20,18,20,16,14,12},
        {8,24,18,24,20,24,18,24,8},
        {6,16,14,18,16,18,14,16,6},
        {4,12,16,14,12,14,16,12,4},
        {2,6,8,6,10,6,8,6,2},
        {0,2,4,4,4,4,4,2,0},
        {0,-2,0,0,0,0,0,-2,0},
        {0,-4,0,0,0,0,0,-4,0}
    },
    { /* R */
        {14,14,12,18,16,18,12,14,14},
        {16,20,18,24,26,24,18,20,16},
        {12,12,12,18,18,18,12,12,12},
        {12,18,16,20,20,20,16,18,12},
        {12,14,12,18,18,18,12,14,12},
        {12,16,14,20,20,20,14,16,12},
        {6,10,8,14,14,14,8,10,6},
        {4,8,6,14,12,14,6,8,4},
        {8,4,8,16,8,16,8,4,8},
        {-2,10,6,14,12,14,6,10,-2}
    },
    { /* C */
        {6,4,0,-10,-12,-10,0,4,6},
        {2,2,0,-4,-14,-4,0,2,2},
        {2,2,0,-10,-8,-10,0,2,2},
        {0,0,-2,4,10,4,-2,0,0},
        {0,0,0,2,8,2,0,0,0},
        {-2,0,4,2,6,2,4,0,-2},
        {0,0,0,2,4,2,0,0,0},
        {4,0,8,6,10,6,8,0,4},
        {0,2,4,6,6,6,4,2,0},
        {0,0,2,6,6,6,2,0,0}
    },
    { /* P */
        {0,0,0,20,30,20,0,0,0},
        {10,15,20,30,40,30,20,15,10},
        {8,12,18,26,34,26,18,12,8},
        {6,10,14,20,26,20,14,10,6},
        {4,8,10,14,18,14,10,8,4},
        {2,4,6,8,10,8,6,4,2},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0}
    }
};

static inline int in_board(int x, int y) {
    return x >= 0 && x < 9 && y >= 0 && y < 10;
}

static inline int pidx(char c) {
    switch (c) {
        case 'K': return 0;
        case 'A': return 1;
        case 'B': return 2;
        case 'N': return 3;
        case 'R': return 4;
        case 'C': return 5;
        case 'P': return 6;
        case 'k': return 7;
        case 'a': return 8;
        case 'b': return 9;
        case 'n': return 10;
        case 'r': return 11;
        case 'c': return 12;
        case 'p': return 13;
        default:  return 0;
    }
}

static inline int base_pidx(char c) {
    int i = pidx(c);
    return (i >= 7) ? (i - 7) : i;
}

static inline char to_upper_piece(char p) {
    return (p >= 'a' && p <= 'z') ? (char)(p - 'a' + 'A') : p;
}

static inline int is_own(char p, int side) {
    if (p == '.') return 0;
    if (side == 0) return p >= 'A' && p <= 'Z';
    return p >= 'a' && p <= 'z';
}

static inline int is_enemy(char p, int side) {
    if (p == '.') return 0;
    if (side == 0) return p >= 'a' && p <= 'z';
    return p >= 'A' && p <= 'Z';
}

static inline int pack_mv(int fx, int fy, int tx, int ty) {
    return fx | (fy << 4) | (tx << 8) | (ty << 12);
}
static inline int mv_fx(int m) { return m & 15; }
static inline int mv_fy(int m) { return (m >> 4) & 15; }
static inline int mv_tx(int m) { return (m >> 8) & 15; }
static inline int mv_ty(int m) { return (m >> 12) & 15; }

/* ------------------------------------------------------------------ */
/* Zobrist hashing                                                     */
/* ------------------------------------------------------------------ */

static uint64_t ZOB[14][90];
static uint64_t ZOB_SIDE;
static int g_tables_inited = 0;

static uint64_t rng_state = 0x9e3779b97f4a7c15ULL;

static uint64_t next_rand(void) {
    uint64_t z = (rng_state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static void init_tables(void) {
    int i, j;
    if (g_tables_inited) return;
    for (i = 0; i < 14; i++) {
        for (j = 0; j < 90; j++) {
            ZOB[i][j] = next_rand();
        }
    }
    ZOB_SIDE = next_rand();
    g_tables_inited = 1;
}

/* ------------------------------------------------------------------ */
/* Global search state                                                 */
/* ------------------------------------------------------------------ */

static char g_board[10][9];
static int g_side;                 /* 0 = red, 1 = black */
static int g_king_x[2];
static int g_king_y[2];
static uint64_t g_hash;
static int g_no_capture;

static uint64_t g_hash_hist[MAX_PLY + 8];

static int g_killers[MAX_PLY + 8][2];
static int g_history[2][90][90];

typedef struct {
    uint64_t hash;
    int no_capture;
    char captured;
    char moved;
} Undo;

static Undo g_undo[MAX_PLY + 8];

typedef struct {
    uint64_t key;
    int32_t score;
    uint16_t move;
    int8_t depth;
    uint8_t flag; /* 0 = exact, 1 = upper, 2 = lower */
} TTEntry;

static TTEntry g_tt[TT_SIZE];

static uint64_t g_nodes;
static uint64_t g_node_limit;
static int g_stop;
static clock_t g_start_clock;
static long long g_hard_ms;

static int node_stop(void) {
    g_nodes++;
    if (g_nodes >= g_node_limit) {
        g_stop = 1;
        return 1;
    }
    if ((g_nodes & 2047ULL) == 0) {
        long long elapsed = (long long)(clock() - g_start_clock) * 1000LL / (long long)CLOCKS_PER_SEC;
        if (elapsed >= g_hard_ms) {
            g_stop = 1;
            return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Attack detection                                                    */
/* ------------------------------------------------------------------ */

static int is_in_check(int side) {
    int kx = g_king_x[side];
    int ky = g_king_y[side];
    static const int dx[4] = {1, -1, 0, 0};
    static const int dy[4] = {0, 0, 1, -1};
    int k;

    if (kx < 0 || ky < 0) return 0;

    /* Rooks and flying general */
    for (k = 0; k < 4; k++) {
        int x = kx + dx[k];
        int y = ky + dy[k];
        while (in_board(x, y)) {
            char p = g_board[y][x];
            if (p != '.') {
                if (is_enemy(p, side)) {
                    char pc = to_upper_piece(p);
                    if (pc == 'R' || pc == 'K') return 1;
                }
                break;
            }
            x += dx[k];
            y += dy[k];
        }
    }

    /* Cannons */
    for (k = 0; k < 4; k++) {
        int x = kx + dx[k];
        int y = ky + dy[k];
        while (in_board(x, y) && g_board[y][x] == '.') {
            x += dx[k];
            y += dy[k];
        }
        if (!in_board(x, y)) continue;
        x += dx[k];
        y += dy[k];
        while (in_board(x, y) && g_board[y][x] == '.') {
            x += dx[k];
            y += dy[k];
        }
        if (in_board(x, y)) {
            char p = g_board[y][x];
            if (is_enemy(p, side) && to_upper_piece(p) == 'C') return 1;
        }
    }

    /* Knights */
    {
        static const int ndx[8] = {1, 1, -1, -1, 2, 2, -2, -2};
        static const int ndy[8] = {2, -2, 2, -2, 1, -1, 1, -1};
        for (k = 0; k < 8; k++) {
            int nx = kx + ndx[k];
            int ny = ky + ndy[k];
            char p;
            int lx, ly;
            if (!in_board(nx, ny)) continue;
            p = g_board[ny][nx];
            if (!is_enemy(p, side)) continue;
            if (to_upper_piece(p) != 'N') continue;
            if (ndx[k] == 1 || ndx[k] == -1) {
                lx = nx;
                ly = ny + (ky - ny) / 2;
            } else {
                lx = nx + (kx - nx) / 2;
                ly = ny;
            }
            if (g_board[ly][lx] == '.') return 1;
        }
    }

    /* Pawns */
    if (side == 0) {
        /* Attacked by black pawns 'p' */
        if (in_board(kx, ky - 1) && g_board[ky - 1][kx] == 'p') return 1;
        if (ky >= 5) {
            if (kx - 1 >= 0 && g_board[ky][kx - 1] == 'p') return 1;
            if (kx + 1 < 9 && g_board[ky][kx + 1] == 'p') return 1;
        }
    } else {
        /* Attacked by red pawns 'P' */
        if (in_board(kx, ky + 1) && g_board[ky + 1][kx] == 'P') return 1;
        if (ky <= 4) {
            if (kx - 1 >= 0 && g_board[ky][kx - 1] == 'P') return 1;
            if (kx + 1 < 9 && g_board[ky][kx + 1] == 'P') return 1;
        }
    }

    return 0;
}

/* ------------------------------------------------------------------ */
/* Pseudo-legal move generation                                        */
/* ------------------------------------------------------------------ */

static int gen_moves(int *moves) {
    int n = 0;
    int side = g_side;
    int y, x;

    for (y = 0; y < 10; y++) {
        for (x = 0; x < 9; x++) {
            char p = g_board[y][x];
            char pc;
            if (!is_own(p, side)) continue;
            pc = to_upper_piece(p);

            if (pc == 'K') {
                static const int dx[4] = {1, -1, 0, 0};
                static const int dy[4] = {0, 0, 1, -1};
                int k;
                for (k = 0; k < 4; k++) {
                    int nx = x + dx[k];
                    int ny = y + dy[k];
                    if (nx < 3 || nx > 5) continue;
                    if (side == 0) {
                        if (ny < 7 || ny > 9) continue;
                    } else {
                        if (ny < 0 || ny > 2) continue;
                    }
                    if (!is_own(g_board[ny][nx], side)) {
                        moves[n++] = pack_mv(x, y, nx, ny);
                    }
                }
            } else if (pc == 'A') {
                static const int dx[4] = {1, 1, -1, -1};
                static const int dy[4] = {1, -1, 1, -1};
                int k;
                for (k = 0; k < 4; k++) {
                    int nx = x + dx[k];
                    int ny = y + dy[k];
                    if (nx < 3 || nx > 5) continue;
                    if (side == 0) {
                        if (ny < 7 || ny > 9) continue;
                    } else {
                        if (ny < 0 || ny > 2) continue;
                    }
                    if (!is_own(g_board[ny][nx], side)) {
                        moves[n++] = pack_mv(x, y, nx, ny);
                    }
                }
            } else if (pc == 'B') {
                static const int dx[4] = {2, 2, -2, -2};
                static const int dy[4] = {2, 2, -2, -2};
                int k;
                for (k = 0; k < 4; k++) {
                    int nx = x + dx[k];
                    int ny = y + dy[k];
                    int ex, ey;
                    if (!in_board(nx, ny)) continue;
                    if (side == 0) {
                        if (ny < 5) continue;
                    } else {
                        if (ny > 4) continue;
                    }
                    ex = x + dx[k] / 2;
                    ey = y + dy[k] / 2;
                    if (g_board[ey][ex] != '.') continue;
                    if (!is_own(g_board[ny][nx], side)) {
                        moves[n++] = pack_mv(x, y, nx, ny);
                    }
                }
            } else if (pc == 'N') {
                static const int dx[8] = {1, 2, 2, 1, -1, -2, -2, -1};
                static const int dy[8] = {2, 1, -1, -2, -2, -1, 1, 2};
                int k;
                for (k = 0; k < 8; k++) {
                    int nx = x + dx[k];
                    int ny = y + dy[k];
                    int lx, ly;
                    if (!in_board(nx, ny)) continue;
                    if (dx[k] == 1 || dx[k] == -1) {
                        lx = x;
                        ly = y + dy[k] / 2;
                    } else {
                        lx = x + dx[k] / 2;
                        ly = y;
                    }
                    if (g_board[ly][lx] != '.') continue;
                    if (!is_own(g_board[ny][nx], side)) {
                        moves[n++] = pack_mv(x, y, nx, ny);
                    }
                }
            } else if (pc == 'R') {
                static const int dx[4] = {1, -1, 0, 0};
                static const int dy[4] = {0, 0, 1, -1};
                int k;
                for (k = 0; k < 4; k++) {
                    int nx = x + dx[k];
                    int ny = y + dy[k];
                    while (in_board(nx, ny)) {
                        char t = g_board[ny][nx];
                        if (t == '.') {
                            moves[n++] = pack_mv(x, y, nx, ny);
                        } else {
                            if (!is_own(t, side)) {
                                moves[n++] = pack_mv(x, y, nx, ny);
                            }
                            break;
                        }
                        nx += dx[k];
                        ny += dy[k];
                    }
                }
            } else if (pc == 'C') {
                static const int dx[4] = {1, -1, 0, 0};
                static const int dy[4] = {0, 0, 1, -1};
                int k;
                for (k = 0; k < 4; k++) {
                    int nx = x + dx[k];
                    int ny = y + dy[k];
                    while (in_board(nx, ny) && g_board[ny][nx] == '.') {
                        moves[n++] = pack_mv(x, y, nx, ny);
                        nx += dx[k];
                        ny += dy[k];
                    }
                    if (!in_board(nx, ny)) continue;
                    /* (nx, ny) is the screen; jump over it */
                    nx += dx[k];
                    ny += dy[k];
                    while (in_board(nx, ny) && g_board[ny][nx] == '.') {
                        nx += dx[k];
                        ny += dy[k];
                    }
                    if (in_board(nx, ny) && !is_own(g_board[ny][nx], side)) {
                        moves[n++] = pack_mv(x, y, nx, ny);
                    }
                }
            } else if (pc == 'P') {
                int fy = y + (side == 0 ? -1 : 1);
                if (in_board(x, fy) && !is_own(g_board[fy][x], side)) {
                    moves[n++] = pack_mv(x, y, x, fy);
                }
                if ((side == 0 && y <= 4) || (side == 1 && y >= 5)) {
                    if (in_board(x - 1, y) && !is_own(g_board[y][x - 1], side)) {
                        moves[n++] = pack_mv(x, y, x - 1, y);
                    }
                    if (in_board(x + 1, y) && !is_own(g_board[y][x + 1], side)) {
                        moves[n++] = pack_mv(x, y, x + 1, y);
                    }
                }
            }
        }
    }

    return n;
}

/* ------------------------------------------------------------------ */
/* Make / unmake                                                       */
/* ------------------------------------------------------------------ */

static void make_move(int mv, int ply) {
    int fx = mv_fx(mv);
    int fy = mv_fy(mv);
    int tx = mv_tx(mv);
    int ty = mv_ty(mv);
    char moved = g_board[fy][fx];
    char cap = g_board[ty][tx];
    Undo *u = &g_undo[ply];
    int from = fy * 9 + fx;
    int to = ty * 9 + tx;

    u->hash = g_hash;
    u->no_capture = g_no_capture;
    u->captured = cap;
    u->moved = moved;

    g_hash ^= ZOB[pidx(moved)][from];
    g_hash ^= ZOB[pidx(moved)][to];
    if (cap != '.') {
        g_hash ^= ZOB[pidx(cap)][to];
        g_no_capture = 0;
    } else {
        g_no_capture++;
    }
    g_hash ^= ZOB_SIDE;

    g_board[ty][tx] = moved;
    g_board[fy][fx] = '.';

    if (moved == 'K') {
        g_king_x[0] = tx;
        g_king_y[0] = ty;
    } else if (moved == 'k') {
        g_king_x[1] = tx;
        g_king_y[1] = ty;
    }
    if (cap == 'K') {
        g_king_x[0] = -1;
        g_king_y[0] = -1;
    } else if (cap == 'k') {
        g_king_x[1] = -1;
        g_king_y[1] = -1;
    }

    g_side ^= 1;
}

static void unmake_move(int mv, int ply) {
    int fx = mv_fx(mv);
    int fy = mv_fy(mv);
    int tx = mv_tx(mv);
    int ty = mv_ty(mv);
    Undo *u = &g_undo[ply];
    char moved = u->moved;
    char cap = u->captured;

    g_board[fy][fx] = moved;
    g_board[ty][tx] = cap;
    g_hash = u->hash;
    g_no_capture = u->no_capture;
    g_side ^= 1;

    if (moved == 'K') {
        g_king_x[0] = fx;
        g_king_y[0] = fy;
    } else if (moved == 'k') {
        g_king_x[1] = fx;
        g_king_y[1] = fy;
    }
    if (cap == 'K') {
        g_king_x[0] = tx;
        g_king_y[0] = ty;
    } else if (cap == 'k') {
        g_king_x[1] = tx;
        g_king_y[1] = ty;
    }
}

/* ------------------------------------------------------------------ */
/* Evaluation                                                          */
/* ------------------------------------------------------------------ */

static int evaluate(void) {
    int score = 0;
    int y, x;

    for (y = 0; y < 10; y++) {
        for (x = 0; x < 9; x++) {
            char p = g_board[y][x];
            if (p == '.') continue;
            if (p >= 'A' && p <= 'Z') {
                int idx = pidx(p);
                score += PIECE_VAL[idx] + PST[idx][y][x];
            } else {
                int idx = pidx(p) - 7;
                score -= PIECE_VAL[idx] + PST[idx][9 - y][x];
            }
        }
    }

    return (g_side == 0) ? score : -score;
}

/* ------------------------------------------------------------------ */
/* Transposition table                                                 */
/* ------------------------------------------------------------------ */

static void tt_store(uint64_t key, int depth, int score, int flag, int move, int ply) {
    TTEntry *e = &g_tt[key & TT_MASK];
    int adj = score;

    if (e->key != key && (int)e->depth > depth) return;

    if (adj > MATE_BOUND) adj += ply;
    else if (adj < -MATE_BOUND) adj -= ply;

    e->key = key;
    e->score = (int32_t)adj;
    e->move = (uint16_t)(move & 0xFFFF);
    e->depth = (int8_t)depth;
    e->flag = (uint8_t)flag;
}

/* ------------------------------------------------------------------ */
/* Quiescence search                                                   */
/* ------------------------------------------------------------------ */

static int quiesce(int alpha, int beta, int ply, int qply) {
    int in_check;
    int best_score;
    int moves[128];
    int scores[128];
    int n, m, i, side, legal;

    if (node_stop()) return 0;

    g_hash_hist[ply] = g_hash;
    if (ply > 0) {
        if (g_no_capture >= 120) return 0;
        {
            int count = 0;
            for (i = 0; i < ply; i++) {
                if (g_hash_hist[i] == g_hash) {
                    count++;
                    if (count >= 2) return 0;
                }
            }
        }
    }

    if (ply >= MAX_PLY - 4) return evaluate();

    in_check = is_in_check(g_side);
    if (!in_check) {
        int stand = evaluate();
        if (stand >= beta) return stand;
        if (stand > alpha) alpha = stand;
        best_score = stand;
        if (qply >= 10) return best_score;
    } else {
        best_score = -INF_SCORE;
        if (qply >= 16) return evaluate();
    }

    side = g_side;
    n = gen_moves(moves);
    m = 0;

    for (i = 0; i < n; i++) {
        int mv = moves[i];
        int tx = mv_tx(mv);
        int ty = mv_ty(mv);
        char cap = g_board[ty][tx];
        int sc;

        if (!in_check && cap == '.') continue;

        if (cap != '.') {
            int cv = PIECE_VAL[base_pidx(cap)];
            int av = PIECE_VAL[base_pidx(g_board[mv_fy(mv)][mv_fx(mv)])];
            sc = 1000000 + cv * 16 - av;
        } else {
            sc = 0;
        }
        moves[m] = mv;
        scores[m] = sc;
        m++;
    }

    /* insertion sort descending */
    for (i = 1; i < m; i++) {
        int mv = moves[i];
        int sc = scores[i];
        int j = i - 1;
        while (j >= 0 && scores[j] < sc) {
            moves[j + 1] = moves[j];
            scores[j + 1] = scores[j];
            j--;
        }
        moves[j + 1] = mv;
        scores[j + 1] = sc;
    }

    legal = 0;
    for (i = 0; i < m; i++) {
        int mv = moves[i];
        int sc;

        make_move(mv, ply);
        if (is_in_check(side)) {
            unmake_move(mv, ply);
            continue;
        }
        legal++;

        sc = -quiesce(-beta, -alpha, ply + 1, qply + 1);
        unmake_move(mv, ply);
        if (g_stop) return 0;

        if (sc > best_score) {
            best_score = sc;
            if (sc > alpha) {
                alpha = sc;
                if (alpha >= beta) return sc;
            }
        }
    }

    if (in_check && legal == 0) return -MATE_SCORE + ply;
    return best_score;
}

/* ------------------------------------------------------------------ */
/* Alpha-beta search                                                   */
/* ------------------------------------------------------------------ */

static int alphabeta(int depth, int alpha, int beta, int ply, int extLeft) {
    uint64_t key;
    TTEntry *e;
    int ttMove = 0;
    int alphaOrig;
    int inCheck;
    int side;
    int moves[128];
    int scores[128];
    int n, i;
    int bestScore, bestMove, legalCount;

    if (node_stop()) return 0;

    g_hash_hist[ply] = g_hash;
    if (ply > 0) {
        if (g_no_capture >= 120) return 0;
        {
            int count = 0;
            for (i = 0; i < ply; i++) {
                if (g_hash_hist[i] == g_hash) {
                    count++;
                    if (count >= 2) return 0;
                }
            }
        }
    }

    if (ply >= MAX_PLY - 4) return evaluate();
    if (depth <= 0) return quiesce(alpha, beta, ply, 0);

    inCheck = is_in_check(g_side);
    if (inCheck && extLeft > 0) {
        depth++;
        extLeft--;
    }

    key = g_hash;
    e = &g_tt[key & TT_MASK];
    if (e->key == key) {
        ttMove = (int)e->move;
        if ((int)e->depth >= depth) {
            int sc = (int)e->score;
            if (sc > MATE_BOUND) sc -= ply;
            else if (sc < -MATE_BOUND) sc += ply;

            if (e->flag == 0) return sc;
            if (e->flag == 1 && sc <= alpha) return sc;
            if (e->flag == 2 && sc >= beta) return sc;
        }
    }
    alphaOrig = alpha;

    side = g_side;
    n = gen_moves(moves);

    for (i = 0; i < n; i++) {
        int mv = moves[i];
        int sc;
        if (mv == ttMove) {
            sc = 1 << 28;
        } else {
            int tx = mv_tx(mv);
            int ty = mv_ty(mv);
            char cap = g_board[ty][tx];
            if (cap != '.') {
                int cv = PIECE_VAL[base_pidx(cap)];
                int av = PIECE_VAL[base_pidx(g_board[mv_fy(mv)][mv_fx(mv)])];
                sc = 1000000 + cv * 16 - av;
            } else if (mv == g_killers[ply][0]) {
                sc = 900000;
            } else if (mv == g_killers[ply][1]) {
                sc = 850000;
            } else {
                int from = mv_fy(mv) * 9 + mv_fx(mv);
                int to = ty * 9 + tx;
                int h = g_history[side][from][to];
                if (h > 500000) h = 500000;
                sc = h;
            }
        }
        scores[i] = sc;
    }

    /* insertion sort descending */
    for (i = 1; i < n; i++) {
        int mv = moves[i];
        int sc = scores[i];
        int j = i - 1;
        while (j >= 0 && scores[j] < sc) {
            moves[j + 1] = moves[j];
            scores[j + 1] = scores[j];
            j--;
        }
        moves[j + 1] = mv;
        scores[j + 1] = sc;
    }

    bestScore = -INF_SCORE;
    bestMove = 0;
    legalCount = 0;

    for (i = 0; i < n; i++) {
        int mv = moves[i];
        int sc;

        make_move(mv, ply);
        if (is_in_check(side)) {
            unmake_move(mv, ply);
            continue;
        }
        legalCount++;

        sc = -alphabeta(depth - 1, -beta, -alpha, ply + 1, extLeft);
        unmake_move(mv, ply);
        if (g_stop) return 0;

        if (sc > bestScore) {
            bestScore = sc;
            bestMove = mv;
            if (sc > alpha) {
                alpha = sc;
                if (alpha >= beta) {
                    /* beta cutoff */
                    int tx = mv_tx(mv);
                    int ty = mv_ty(mv);
                    if (g_board[ty][tx] == '.') {
                        int from = mv_fy(mv) * 9 + mv_fx(mv);
                        int to = ty * 9 + tx;
                        g_killers[ply][1] = g_killers[ply][0];
                        g_killers[ply][0] = mv;
                        if (g_history[side][from][to] < 400000) {
                            g_history[side][from][to] += depth * depth;
                        }
                    }
                    tt_store(key, depth, sc, 2, mv, ply);
                    return sc;
                }
            }
        }
    }

    if (legalCount == 0) {
        return -MATE_SCORE + ply;
    }

    {
        int flag;
        if (bestScore <= alphaOrig) flag = 1;
        else if (bestScore >= beta) flag = 2;
        else flag = 0;
        tt_store(key, depth, bestScore, flag, bestMove, ply);
    }

    return bestScore;
}

/* ------------------------------------------------------------------ */
/* Public entry point                                                  */
/* ------------------------------------------------------------------ */

int choose_move(const char board[10][9], char side, int time_ms, int out[4]) {
    XqMove legal_moves[256];
    int num_legal;
    int rootMoves[256];
    int rootSide;
    int bestMove;
    int prevBest;
    int depth;
    int y, x, i, j;

    init_tables();

    num_legal = xq_legal_moves(board, side, legal_moves, 256);
    if (num_legal <= 0) return 0;

    rootSide = (side == 'b') ? 1 : 0;

    g_start_clock = clock();

    for (y = 0; y < 10; y++) {
        for (x = 0; x < 9; x++) {
            g_board[y][x] = board[y][x];
        }
    }
    g_side = rootSide;

    g_king_x[0] = g_king_x[1] = -1;
    g_king_y[0] = g_king_y[1] = -1;
    for (y = 0; y < 10; y++) {
        for (x = 0; x < 9; x++) {
            if (g_board[y][x] == 'K') {
                g_king_x[0] = x;
                g_king_y[0] = y;
            } else if (g_board[y][x] == 'k') {
                g_king_x[1] = x;
                g_king_y[1] = y;
            }
        }
    }

    g_hash = 0;
    for (y = 0; y < 10; y++) {
        for (x = 0; x < 9; x++) {
            if (g_board[y][x] != '.') {
                g_hash ^= ZOB[pidx(g_board[y][x])][y * 9 + x];
            }
        }
    }
    if (rootSide == 1) g_hash ^= ZOB_SIDE;

    g_no_capture = 0;
    g_hash_hist[0] = g_hash;

    if (time_ms <= 0) time_ms = 1000;
    g_node_limit = (uint64_t)time_ms * 450ULL;
    if (g_node_limit < 1000ULL) g_node_limit = 1000ULL;
    g_hard_ms = (long long)time_ms + 1500LL;
    g_nodes = 0;
    g_stop = 0;

    memset(g_tt, 0, sizeof(g_tt));
    memset(g_killers, 0, sizeof(g_killers));
    memset(g_history, 0, sizeof(g_history));

    for (i = 0; i < num_legal; i++) {
        rootMoves[i] = pack_mv(legal_moves[i].fx, legal_moves[i].fy,
                               legal_moves[i].tx, legal_moves[i].ty);
    }

    bestMove = rootMoves[0];
    prevBest = rootMoves[0];

    for (depth = 1; depth <= MAX_DEPTH; depth++) {
        int rMoves[256];
        int rScores[256];
        int alpha;
        int bestScore;
        int iterBest;
        int completed;

        for (i = 0; i < num_legal; i++) {
            int mv = rootMoves[i];
            int sc;
            if (mv == prevBest) {
                sc = 1 << 28;
            } else {
                int tx = mv_tx(mv);
                int ty = mv_ty(mv);
                char cap = g_board[ty][tx];
                if (cap != '.') {
                    int cv = PIECE_VAL[base_pidx(cap)];
                    int av = PIECE_VAL[base_pidx(g_board[mv_fy(mv)][mv_fx(mv)])];
                    sc = 1000000 + cv * 16 - av;
                } else {
                    int from = mv_fy(mv) * 9 + mv_fx(mv);
                    int to = ty * 9 + tx;
                    int h = g_history[rootSide][from][to];
                    if (h > 500000) h = 500000;
                    sc = h;
                }
            }
            rMoves[i] = mv;
            rScores[i] = sc;
        }

        /* insertion sort descending */
        for (i = 1; i < num_legal; i++) {
            int mv = rMoves[i];
            int sc = rScores[i];
            j = i - 1;
            while (j >= 0 && rScores[j] < sc) {
                rMoves[j + 1] = rMoves[j];
                rScores[j + 1] = rScores[j];
                j--;
            }
            rMoves[j + 1] = mv;
            rScores[j + 1] = sc;
        }

        alpha = -INF_SCORE;
        bestScore = -INF_SCORE;
        iterBest = rMoves[0];
        completed = 1;

        for (i = 0; i < num_legal; i++) {
            int mv = rMoves[i];
            int sc;

            if (node_stop()) {
                completed = 0;
                break;
            }

            make_move(mv, 0);
            sc = -alphabeta(depth - 1, -INF_SCORE, -alpha, 1, 4);
            unmake_move(mv, 0);

            if (g_stop) {
                completed = 0;
                break;
            }

            if (sc > bestScore) {
                bestScore = sc;
                iterBest = mv;
                if (sc > alpha) alpha = sc;
            }
        }

        if (!completed) break;

        bestMove = iterBest;
        prevBest = iterBest;

        if (bestScore >= MATE_BOUND) break;
        if (bestScore <= -MATE_BOUND) break;
    }

    out[0] = mv_fx(bestMove);
    out[1] = mv_fy(bestMove);
    out[2] = mv_tx(bestMove);
    out[3] = mv_ty(bestMove);
    return 1;
}
