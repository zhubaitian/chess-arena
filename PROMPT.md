# 中国象棋 AI 引擎 · 独立出题提示词（C/C++ 版，自包含）

请用 **C 或 C++（只用标准库）** 实现一个中国象棋 AI 引擎，输出两个文件：`engine.c`（或 `engine.cpp`）和 `engine.json`。
你**不需要手动编译**：项目在测评/对弈时会自动用本机 clang/clang++ 编译并与通信壳链接。编译失败则视为 0 分，请务必保证代码可编译、合法、稳定。

## 一、要实现的函数

在你的 `engine.c` / `engine.cpp` 里实现（C++ 请加 `extern "C"`）：

```c
/*
 * board  : 10 行 × 9 列字符棋盘（x 0..8 从左到右，y 0..9 从上到下；黑方在上、红方在下）
 *          'K','A','B','N','R','C','P' = 红方（帅仕相马车炮兵）
 *          'k','a','b','n','r','c','p' = 黑方（将士象马车炮卒）
 *          '.' = 空
 * side   : 'r' 红方（先行） | 'b' 黑方
 * time_ms: 本步时间预算（毫秒，例如 1000）。超过 time_ms + 2000ms 系统冗余判该局负。
 * out    : 成功时写 out[0]=fx, out[1]=fy, out[2]=tx, out[3]=ty
 * 返回   : 1 = 成功；0 = 无合法着法
 */
int choose_move(const char board[10][9], char side, int time_ms, int out[4]);
```

- 必须返回**合法着法**（不能送将、不能走非法棋步）；非法着法、有合法着法却返回 0、崩溃或超时都判该局负。
- 建议思考时间控制在 `time_ms` 的 70%~80% 以内（可用 `clock_gettime(CLOCK_MONOTONIC)` 计时）。
- 不能使用第三方库、现成引擎、联网；只写纯算法。
- **只需要输出一个源文件**：`engine.c`（或 `engine.cpp`）。规则代码直接放在这个文件里（第四节），不要额外输出 `.h` 或依赖其他文件。
- `engine.cpp` 请确保 `choose_move` 使用 `extern "C"` 链接（写成 `extern "C" int choose_move(...)`，或包含 `engine_api.h` 的声明方式）。

## 二、`engine.json`

```json
{ "model": "<模型名称与版本>", "author": "", "description": "<一句话算法思路>" }
```

## 三、规则要点

- 棋盘 9 列 × 10 行，红方先行；红方在下（y=5..9），黑方在上（y=0..4）。
- 帅/将：九宫内走一步直线；将帅不能照面（同列中间无子时视为互相攻击）。
- 仕/士：九宫内斜走一步。相/象：走“田”字，塞象眼不能走，不能过河（红 y≥5，黑 y≤4）。
- 马：走“日”字，蹩马腿不能走。车：直线任意距离。炮：直线走，隔一个棋子吃子。
- 兵/卒：只能向前一步；过河后可以左右横走一步，不能后退。
- 被将军必须应将；走完后自己的将/帅不能被攻击（包括不能将帅照面）。
- 一方无任何合法着法即负（被将死或困毙）。
- 评测判和：同一局面出现 3 次、连续 120 手无吃子、总手数达到 300；未实现长将/长捉禁例。

## 四、规则参考实现（可直接粘贴进 `engine.c` 顶部使用）

下面是一份可直接使用的 C 规则代码（与项目规则引擎一致），包含：
`xq_initial / xq_apply / xq_legal_moves / xq_in_check / xq_piece_moves / xq_value / xq_count_pieces` 等函数。
把它原样放在 `choose_move` 之前即可（`engine.cpp` 也可以直接用，已加 `extern "C"` 保护）。

```c
#include <string.h>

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

#ifdef __cplusplus
}
#endif

#include <string.h>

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

```

## 五、可选：使用项目自带的规则库

如果你的引擎放在本项目 `engines/<模型名>/` 下并且能访问项目，也可以不粘贴上面的代码，直接：

```c
#include "engine_api.h"
#include "rules_c.h"
```
（编译时项目已加 `-I src`，`rules_c.c` 会自动一起链接。）

## 六、自测要求

写完后请自己编译运行确认（例如 `clang -O2 -std=c11 engine.c -lm -o /tmp/e && /tmp/e` 写个临时 main 测试，临时 main 不要留在最终文件里）：
1. 初始局面 `xq_legal_moves(board, 'r', ...)` 数量为 44；
2. `choose_move` 在初始局面及轮红/轮黑的中局局面都返回合法着法，且耗时不超过 `time_ms`；
3. 无合法着法时返回 0。

## 七、输出格式

请只输出：
1. 完整的 `engine.c`（或 `engine.cpp`）代码（含规则实现 + AI 算法）；
2. `engine.json` 内容（`model` 写实际模型名称与版本，`description` 写一句话算法思路）。

不要输出多余说明。算法越强越好（例如 alpha-beta/迭代加深、子力与位置评估、吃子延伸、时间管理、置换表等），但首先要保证可编译、合法、稳定、不超时。
