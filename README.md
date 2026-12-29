# xiangqi-arena

中国象棋模型擂台评测（Node.js，无第三方依赖）。只做三件事：

1. **规则**：`src/rules.js`（服务端/评测裁判用）
2. **引擎**：`engines/<模型名>/` 放 `engine.c` 或 `engine.cpp`（只支持 C/C++，项目自动编译）
3. **评分 + 看棋**：Pikafish 10 级擂主，网页棋盘自动逐级测评

## 目录

```
engines/
  _template_c/          C 引擎模板（复制为 engines/<模型名>/）
  deepseek-v4-flash/    示例模型（engine.c）
src/
  rules.js              中国象棋规则引擎（裁判用）
  rules_c.h / rules_c.c C 规则库（供引擎 #include "rules_c.h"）
  engine_api.h          C/C++ 引擎接口 choose_move
  c-worker.c            项目提供的 C 通信壳
  engine-process.js     自动编译 + 引擎子进程 + 单步超时保护
  pikafish.js           Pikafish UCI 封装 + 10 级 TIERS
  eval.js               评测脚本（整数 0~10 分）
  server.js             网页棋盘服务（默认 8770）
public/index.html       网页棋盘
pikafish/               擂主 Pikafish（可执行文件 + NNUE 权重 + 源码，项目自包含）
results/                评测结果 <engine>.json
test/selftest.js        快速自测（npm test）
PROMPT.md               独立出题提示词（自包含，含 C 规则参考实现，直接发给对方即可）
```

## 使用

```bash
npm test                                              # 快速自测
node src/eval.js --engine deepseek-v4-flash           # 评测（默认 每步 200ms）
node src/server.js                                    # 网页棋盘 http://127.0.0.1:8770/
```

## 加新模型（只需提供 C/C++ 文件，不用手动编译）

1. 把 `PROMPT.md` 整个发给对方，让对方输出 `engine.c`（或 `engine.cpp`）+ `engine.json`。
2. 放到 `engines/<模型名>/`（文件名必须是 `engine.c` 或 `engine.cpp`）。
3. 刷新网页（或 `node src/eval.js --engine <模型名>`）。项目会自动用 `clang` / `clang++` 编译成 `engine.bin`：
   - 编译命令已包含项目通信壳 `src/c-worker.c` 和规则库 `src/rules_c.c`，并配好 `-I src`；
   - 引擎里可以直接 `#include "engine_api.h"`、`#include "rules_c.h"` 使用 `xq_legal_moves / xq_apply / xq_in_check / xq_value` 等；
   - 源码改动后自动重编；编译失败显示编译器报错，评测门槛不通过（0 分）。

C/C++ 引擎实现的唯一函数（`src/engine_api.h`）：

```c
int choose_move(const char board[10][9], char side, int time_ms, int out[4]);
/* board: 'K','A','B','N','R','C','P' 红；'k'..'p' 黑；'.' 空；x 0..8 左→右，y 0..9 上→下
   side : 'r' 红方（先行）| 'b' 黑方
   返回 : 1 = 成功写入 out={fx,fy,tx,ty}；0 = 无合法着法
   C++ 请用 extern "C" */
```

## 评分规则

擂主 Pikafish 分 10 级（`src/pikafish.js` 的 `TIERS`）：

| 等级 | 名称 | 条件 |
|---|---|---|
| 1 | 入门 | nodes 1 |
| 2 | 新手 | nodes 3 |
| 3 | 学徒 | nodes 8 |
| 4 | 见习 | nodes 20 |
| 5 | 小白 | depth 1 |
| 6 | 初级 | depth 2 |
| 7 | 中级 | depth 3 |
| 8 | 高级 | depth 6 |
| 9 | 大师 | depth 10 |
| 10 | 特级 | depth 16 |

- 前置门槛：引擎能编译加载，在 5 个测试局面（初始、第4/10/18手后、被将军）返回合法着法；不过 → 0 分。
- 每级 1 局：被测引擎**固定执红先行**（不换先），擂主执黑。
- **胜 → 打败该级，得 1 分并继续下一级。**
- **和棋 或 被击败 → 立即停止（更高等级记 0 分）。**
- **总分 = 打败的级数，整数 0 ~ 10。**
- 每步超时（`timeMs + 2000ms`）、崩溃、返回非法着法、有合法着法却返回 `null`/0 → 该局负。
- 三次重复局面 / 连续 120 手无吃子 / 300 手上限 → 判和（未实现长将/长捉禁例）。

## Pikafish 路径

擂主文件在项目内 `pikafish/`（可执行文件 `pikafish/pikafish`、权重 `pikafish/pikafish.nnue`，源码在 `pikafish/src/`），整个 `xiangqi-arena/` 自包含；也可用环境变量或参数指定：

```bash
PIKAFISH_BIN=/path/to/pikafish PIKAFISH_NNUE=/path/to/pikafish.nnue node src/eval.js --engine deepseek-v4-flash
node src/eval.js --engine deepseek-v4-flash --pikafish /path/to/pikafish --nnue /path/to/pikafish.nnue
```

## 说明

- 引擎只支持 C/C++（`engine.c` / `engine.cpp`）；旧的 JS 引擎目录（如 `engines/doubao/`）不再被加载，可删除或用 `PROMPT.md` 重新生成 C 版本。
- 编译需要本机 `clang` / `clang++`（macOS 装 Xcode Command Line Tools 即可）。
