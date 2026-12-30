# 中国象棋 AI 引擎 · 出题提示词（C/C++，精简自包含）

请用 **C 或 C++（只用标准库）** 实现一个中国象棋 AI 引擎，只输出两个文件：`engine.c`（或 `engine.cpp`）和 `engine.json`。
不需要手动编译：项目会自动用本机 clang/clang++ 编译你的源文件，并与通信壳、规则库（`src/rules_c.c`）链接（编译带 `-I src`）。编译失败视为 0 分，请务必保证代码可编译、合法、稳定。

## 一、接口

在源文件开头 `#include "engine_api.h"` 和 `#include "rules_c.h"`，实现（C++ 用 `extern "C"`，`engine_api.h` 已处理）：
`int choose_move(const char board[10][9], char side, int time_ms, int out[4]);`

- `board`：10 行 × 9 列字符棋盘；x 0..8 左→右，y 0..9 上→下；黑方在上（y 0..4）、红方在下（y 5..9）。
  - `'K','A','B','N','R','C','P'` 红方（帅仕相马车炮兵）；`'k','a','b','n','r','c','p'` 黑方；`'.'` 空。
- `side`：`'r'` 红方（先行）/ `'b'` 黑方。
- `time_ms`：本步时间预算（毫秒，网页默认 1000）。超过 `time_ms + 2000ms` 判该局负；建议实际用时控制在 `time_ms` 的 70%~80%（可用 `clock_gettime(CLOCK_MONOTONIC)`）。
- `out`：成功写 `out[0]=fx, out[1]=fy, out[2]=tx, out[3]=ty`，返回 1；无合法着法返回 0。
- 必须返回合法着法；非法着法、有合法着法却返回 0、崩溃、超时均判该局负。不能用第三方库、现成引擎、联网；不要定义 `main`，不要读写文件；只输出单个源文件，不要额外 `.h`。

## 二、可直接使用的规则库（已自动链接，无需自己写规则）

`#include "rules_c.h"` 后可用：

- `int xq_legal_moves(const char board[10][9], char side, XqMove *out, int max_moves)`：生成全部合法着法（`XqMove` 含 `fx,fy,tx,ty`），返回数量（初始局面为 44）。
- `void xq_apply(const char src[10][9], char dst[10][9], int fx, int fy, int tx, int ty)`：复制并走一步棋。
- `int xq_in_check(const char board[10][9], char side)`：该方是否被将军（含将帅照面）。
- `int xq_piece_moves(const char board[10][9], int x, int y, int *out_xy, int max_moves)`：单子伪合法着法。
- `int xq_value(char ch)`：子力价值（K 20000, R 900, N 400, C 450, A 200, B 200, P 100，大小写同值）；`int xq_count_pieces(board)`；`void xq_initial(board)`；宏 `XQ_COLS/XQ_ROWS/XQ_MATE/XQ_INF`。

生成着法请直接调用 `xq_legal_moves`，不要自己重写规则。项目会自动用真实规则库编译和校验；**不要**在本地搭建 mock 规则库、做交叉验证、批量对弈或长时间自测（既慢又无必要），直接输出最终代码即可。

## 三、规则与评测要点

- 红先，红下黑上；被将军必须应将，走完后己方将帅不能被攻击；一方无合法着法即负（将死或困毙）。
- 象棋规则简述：帅/将九宫内一步直线且不能照面；仕/士九宫斜一步；相/象走田字、塞象眼、不过河；马走日、蹩马腿；车直线任意；炮隔一子吃子；兵/卒过河前只能前进、过河后可左右一步。
- 判和：同一局面第 3 次、连续 120 手无吃子、总手数达 300（未实现长将/长捉禁例）。
- 测评方式：模型固定执红先行，按 Pikafish 10 级逐级对下，每级 1 局，胜才晋级 +1 分，和棋或负立即停止。

## 四、engine.json

`{ "model": "<模型名称与版本>", "author": "", "description": "<一句话算法思路>" }`

## 五、输出格式

只输出：

1. 完整的 `engine.c`（或 `engine.cpp`）代码（含 AI 算法，规则可直接调用上方规则库）；
2. `engine.json` 内容（`model` 写实际模型名称与版本，`description` 写一句话算法思路）。

不要输出多余说明。算法越强越好（如 alpha-beta/迭代加深、子力与位置评估、置换表、吃子延伸、时间管理等），但首先要保证可编译、合法、稳定、不超时。
