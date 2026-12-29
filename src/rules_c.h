#ifndef RULES_C_H
#define RULES_C_H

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

#endif /* RULES_C_H */
