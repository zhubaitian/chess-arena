#ifndef ENGINE_API_H
#define ENGINE_API_H

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 被测 C/C++ 引擎需要实现的唯一函数：
 *   board  : 10 行 × 9 列字符棋盘（'K','A','B','N','R','C','P' 红；'k'..'p' 黑；'.' 空）
 *            x 0..8 从左到右，y 0..9 从上到下，黑方在上、红方在下
 *   side   : 'r' 红方（先行） | 'b' 黑方
 *   time_ms: 本步时间预算（毫秒）
 *   out    : 返回时写 out[0]=fx, out[1]=fy, out[2]=tx, out[3]=ty
 * 返回值   : 1 = 成功写入合法着法；0 = 无合法着法
 */
int choose_move(const char board[10][9], char side, int time_ms, int out[4]);

#ifdef __cplusplus
}
#endif

#endif /* ENGINE_API_H */
