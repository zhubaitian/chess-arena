---
name: engine-bench
description: 用 pi 当前会话接入的模型和思考深度，按 PROMPT.md 的出题提示词生成一个中国象棋引擎目录（engines/<目录>/engine.c 和 engine.json）。当用户说「跑 engine-bench」「用当前模型生成引擎」「让当前模型按 PROMPT.md 写一个引擎」「bench 当前模型」时用。
---

# engine-bench

**目标：一条命令，让当前 pi 会话选中的模型和思考档位，按项目根目录 `PROMPT.md` 生成一个全新的引擎目录。**

只运行脚本，不要自己写 `engine.c` / `engine.json`。

## 运行

在项目根目录：

```bash
node .pi/skills/engine-bench/scripts/bench.js [目录名] [选项]
```

- 可选 `[目录名]`：写入 `engines/<目录名>/`。不传时默认用 `<模型ID>-<思考档位>` 生成（全小写、非字母数字转 `-`，如 `deepseek-flash-medium`、`gpt-6.3-astra-max`），以便同一模型不同思考深度分开保存。
- 用户在 `/skill:engine-bench` 后给了名字（例如 `/skill:engine-bench deepseek-v4-flash-max`），把它作为目录名传给脚本。
- 目录已存在且非空时：脚本在终端里会提示 `是否覆盖？[y/N]`；在 pi 工具里运行时会报错提示已存在。**此时必须先问用户是否覆盖/继续**，用户明确同意后才加 `--force` 重跑；不要擅自覆盖。
- 其它选项：`--dry-run`（只打印将使用的模型/档位/命令，不调用模型）、`--timeout-ms <ms>`（默认 1200000）、`--no-compile`（跳过生成后的 clang 编译校验）、`--prompt <path>`（默认项目根 `PROMPT.md`）。

脚本会自动完成：

1. 从 `PI_PROVIDER` / `PI_MODEL` / `PI_REASONING_LEVEL` 读取当前 pi 会话的模型与思考档位
   （不在 pi 会话里时回退到 `~/.pi/agent/settings.json` 的默认模型/档位）。
2. 启动一个干净的 `pi -p` 子进程：固定 `--provider`/`--model`/`--thinking`，禁用工具、MCP、项目上下文文件和技能，只把 `PROMPT.md` 作为用户提示词，要求模型输出两个 Markdown 代码块（`engine.c` 和 `engine.json`）。
3. 解析并校验两个代码块，写入 `engines/<目录>/engine.c` 与 `engine.json`（不写别的文件）。
4. 用项目真实编译参数（`clang -O2 -std=c11 -I src ...`）做一次编译校验，确认能编译成引擎。
5. 打印结果摘要和下一步评测命令。

## 汇报给用户

把脚本输出里的这几项告诉用户：使用的模型/思考档位、写入的文件路径、编译校验是否通过；失败时贴出脚本给的错误摘要（原始模型输出保留在它打印的 `/tmp/...raw.txt` 里）。
最后可提示评测命令：`node src/eval.js --engine <目录名>`。
