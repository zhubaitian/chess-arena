# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## 项目概述

中国象棋模型擂台评测（Node.js，无第三方依赖；Node >= 18，本机需 `clang`/`clang++`）。
评测对象是 `engines/<模型名>/engine.c`（或 `engine.cpp`）实现的 AI 引擎，擂主是项目自带的 Pikafish（10 级，`pikafish/pikafish` + `pikafish/pikafish.nnue`）。说明文档面向中文，注释与日志均为中文。

## 常用命令

```bash
npm test                                         # 快速自测 test/selftest.js
node src/eval.js --engine deepseek-v4-flash      # 评测，写 results/<engine>.json（默认每步 200ms）
node src/eval.js --engine <name> --time-ms 1000 --games 2 --no-save
npm start                                        # 网页棋盘 http://127.0.0.1:8770/（--port N --no-open）
```

- `npm test` 覆盖规则、UCI 坐标/FEN、自动编译并调用 `deepseek-v4-flash`、Pikafish 自测（找不到 Pikafish 时跳过）。没有其他单测框架。
- Pikafish 路径可用 `--pikafish` / `--nnue` 参数或 `PIKAFISH_BIN` / `PIKAFISH_NNUE` 环境变量覆盖；编译器可用 `CC` / `CXX` 覆盖。

## 核心架构

三条链路共用同一套坐标与规则：

1. **规则裁判（JS）** — `src/rules.js`：`legalMoves / applyMove / inCheck / pieceMoves / countPieces`，评测与网页服务都用它来校验着法。
2. **被测引擎（C/C++ 子进程）** — `src/engine-process.js` + `src/c-worker.c`：
   - `engines/<name>/` 下找 `engine.c` 或 `engine.cpp`/`engine.cc`（`resolveEngine`），自动用 clang/clang++ 编译 `engine.<ext>` + `src/c-worker.c` + `src/rules_c.c` → `engines/<name>/engine.bin`，依赖（含 `engine_api.h`、`rules_c.h`）mtime 更新时自动重编。
   - 子进程文本协议：stdin 输入 `"r|b time_ms"` + 10 行棋盘，stdout 输出 `"fx fy tx ty"` 或 `"null"`。
   - 引擎唯一需实现的函数是 `choose_move(board, side, time_ms, out)`（`src/engine_api.h`），可直接 `#include "rules_c.h"` 用 C 规则库（`xq_legal_moves / xq_apply / xq_in_check / xq_value` 等，实现在 `src/rules_c.c`）。`rules.js` 与 `rules_c.c` 是两套独立实现，改动规则时两边都要改。
   - `EngineProcess.move()` 带超时保护：超时会 kill 进程，下次调用自动重启。
3. **Pikafish 擂主** — `src/pikafish.js`：UCI 封装 + 10 级 `TIERS`（1~4 级 `go nodes 1/3/8/20`，5~10 级 `go depth 1/2/3/6/10/16`），含 `boardToFen`、`uciToMove`/`moveToUci`。注意文件头注释写“每级 2 局红黑各一”已过时；实际评分逻辑在 `src/eval.js`。

### 评测流程（`src/eval.js`）

前置门槛（能编译启动 + 5 个测试局面返回合法着法）→ 逐级对局：被测引擎**固定执红先行**，每级 1 局（`--games` 可加），**胜才晋级得 1 分，和棋或负立即停止**，总分 0~10。每步超时 `timeMs + 2000ms`；非法着法/崩溃/有合法着法却返回 null/0 → 该局负；同一局面 3 次、连续 120 手无吃子、300 手上限 → 判和（无长将/长捉禁例）。结果写入 `results/<engine>.json`。

### 网页服务（`src/server.js` + `public/index.html`）

仅监听 127.0.0.1。API：`GET /api/xiangqi/engines|init`、`POST /api/xiangqi/move|ai`。Pikafish 单例经 `withPikafish` 串行访问；被测引擎子进程按 engine id 缓存在 `engineProcs` Map 中（`_` 开头的目录被忽略，如 `_template_c`）。

## 新增/修改引擎

- 新引擎：复制 `engines/_template_c/` 为 `engines/<模型名>/`，实现 `choose_move`，填写 `engine.json`（`model` / `author` / `description`）。给外部模型的出题提示词是 `PROMPT.md`（自包含，含 C 规则参考）。
- 只支持 C/C++；`engines/doubao/` 是旧的 JS 引擎，不再被加载。
- 引擎崩溃/超时的调试：直接运行 `engines/<name>/engine.bin` 按上述文本协议喂输入，或查看评测输出中的编译器报错 / `engine.json` 摘要。

## 坐标系

- 棋盘 10 行 × 9 列，`board[y][x]`，x 0..8 左→右，y 0..9 上→下；黑方在上（y 0..4），红方在下（y 5..9）。
- 棋子：`K A B N R C P` 红，`k a b n r c p` 黑，`.` 空。
- Pikafish UCI：文件 a-i = x 0..8，rank = 9 - y（如 `h2e2` → `[7,7,4,7]`）。
