#!/usr/bin/env node
'use strict';
/*
 * engine-bench：用当前 pi 会话的模型 + 思考档位，按 PROMPT.md 生成引擎目录。
 *
 * 用法:
 *   node .pi/skills/engine-bench/scripts/bench.js [目录名] [选项]
 *   --dir <name>         指定 engines/<name>/（等价于位置参数；默认 <模型>-<思考档位>）
 *   --force              目录已存在时覆盖 engine.c / engine.json
 *   --dry-run            只打印将使用的模型/档位/命令，不调用模型
 *   --timeout-ms <ms>    子进程 pi 超时（默认 1200000 = 20 分钟）
 *   --no-compile         生成后不做 clang 编译校验
 *   --prompt <path>      提示词文件（默认项目根 PROMPT.md）
 */
const { spawnSync } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');

const ROOT = path.resolve(__dirname, '../../../..');
const ENGINES_DIR = path.join(ROOT, 'engines');
const AGENT_DIR = process.env.PI_CODING_AGENT_DIR || path.join(os.homedir(), '.pi', 'agent');

function fail(msg, code = 1) {
  console.error('[失败] ' + msg);
  process.exit(code);
}

function printHelp() {
  console.log(`用法: node .pi/skills/engine-bench/scripts/bench.js [目录名] [选项]
  --dir <name>         engines/<name>/（默认 <模型ID>-<思考档位>）
  --force              覆盖已存在的 engine.c / engine.json
  --dry-run            只打印配置与命令，不实际调用模型
  --timeout-ms <ms>    模型子进程超时，默认 1200000
  --no-compile         跳过生成后的编译校验
  --prompt <path>      提示词文件，默认 PROMPT.md`);
}

function parseArgs(argv) {
  const a = {
    dir: null,
    force: false,
    dryRun: false,
    timeoutMs: 1200000,
    compile: true,
    promptPath: path.join(ROOT, 'PROMPT.md'),
  };
  for (let i = 0; i < argv.length; i++) {
    const k = argv[i];
    const val = () => {
      if (i + 1 >= argv.length) fail('参数缺少值: ' + k);
      return argv[++i];
    };
    if (k === '--dir') a.dir = val();
    else if (k === '--force') a.force = true;
    else if (k === '--dry-run') a.dryRun = true;
    else if (k === '--timeout-ms') {
      a.timeoutMs = Number(val());
      if (!Number.isFinite(a.timeoutMs) || a.timeoutMs <= 0) fail('--timeout-ms 必须是正整数');
    } else if (k === '--no-compile') a.compile = false;
    else if (k === '--prompt') a.promptPath = path.resolve(val());
    else if (k === '--help' || k === '-h') { printHelp(); process.exit(0); }
    else if (k.startsWith('-')) fail('未知参数: ' + k);
    else if (!a.dir) a.dir = k;
    else fail('多余参数: ' + k);
  }
  return a;
}

function readJson(p) {
  try { return JSON.parse(fs.readFileSync(p, 'utf8')); } catch (e) { return null; }
}

function slugify(s) {
  return String(s)
    .toLowerCase()
    .replace(/[^a-z0-9]+/g, '-')
    .replace(/^-+|-+$/g, '')
    .slice(0, 80);
}

function resolveModelConfig() {
  const settings = readJson(path.join(AGENT_DIR, 'settings.json')) || {};
  const provider = process.env.PI_PROVIDER || settings.defaultProvider || null;
  const model = process.env.PI_MODEL || settings.defaultModel || null;
  if (!provider || !model) {
    fail('无法确定当前模型：请通过 pi（bash 工具提供 PI_PROVIDER/PI_MODEL）运行，或在 ~/.pi/agent/settings.json 配置默认模型');
  }
  const map = settings.modelThinkingLevels || {};
  const thinking =
    process.env.PI_REASONING_LEVEL ||
    map[`${provider}/${model}`] ||
    settings.defaultThinkingLevel ||
    'high';
  return { provider, model, thinking, _settings: settings };
}

function validateDirName(name) {
  if (!name || typeof name !== 'string') fail('目录名为空');
  if (name.startsWith('.') || name.startsWith('_')) fail('目录名不能以 . 或 _ 开头（_ 开头目录会被评测忽略，如 _template_c）');
  if (/[\\/]/.test(name) || name.includes('..')) fail('目录名不能包含路径分隔符或 ..');
  if (!/^[A-Za-z0-9][A-Za-z0-9._-]*$/.test(name)) fail('目录名只能包含字母、数字、点、下划线和连字符: ' + name);
  return name;
}

function stripAnsi(s) {
  return String(s || '').replace(/\x1b\[[0-9;]*[A-Za-z]/g, '');
}

function parseFences(text) {
  const fences = [];
  const re = /(```|~~~)([^\n]*)\n([\s\S]*?)\1/g;
  let m;
  while ((m = re.exec(text)) !== null) {
    const lang = m[2].trim().split(/\s+/)[0].toLowerCase();
    fences.push({ lang, code: m[3].replace(/\r\n/g, '\n').replace(/\s+$/, '\n') });
  }
  return fences;
}

function findJsonObjects(text) {
  const found = [];
  for (let i = 0; i < text.length; i++) {
    if (text[i] !== '{') continue;
    let depth = 0;
    let inStr = false;
    let esc = false;
    let end = -1;
    for (let j = i; j < text.length; j++) {
      const ch = text[j];
      if (inStr) {
        if (esc) esc = false;
        else if (ch === '\\') esc = true;
        else if (ch === '"') inStr = false;
        continue;
      }
      if (ch === '"') inStr = true;
      else if (ch === '{') depth++;
      else if (ch === '}') {
        depth--;
        if (depth === 0) { end = j; break; }
      }
    }
    if (end === -1) continue;
    const raw = text.slice(i, end + 1);
    if (!raw.includes('"model"')) continue;
    try {
      const obj = JSON.parse(raw);
      if (obj && typeof obj === 'object' && !Array.isArray(obj) && typeof obj.model === 'string') {
        found.push({ raw, obj, start: i, end: end + 1 });
      }
    } catch (e) { /* not JSON */ }
  }
  return found;
}

function parseOutput(rawText) {
  const text = stripAnsi(rawText);
  const fences = parseFences(text);

  // ---- engine.c ----
  let cCandidates = fences.filter((f) => /\bchoose_move\s*\(/.test(f.code));
  cCandidates.sort((a, b) => {
    const ac = /^(c|cpp|c\+\+|c11|h)$/.test(a.lang) ? 1 : 0;
    const bc = /^(c|cpp|c\+\+|c11|h)$/.test(b.lang) ? 1 : 0;
    if (ac !== bc) return bc - ac;
    return b.code.length - a.code.length;
  });
  let cCode = cCandidates.length ? cCandidates[0].code : null;
  let cFromFence = Boolean(cCode);

  // 非代码块输出：从 #include 开始截到 JSON 对象之前
  if (!cCode) {
    const inc = text.indexOf('#include');
    if (inc !== -1) {
      const objs = findJsonObjects(text).filter((o) => o.start > inc);
      const cut = objs.length ? objs[0].start : text.length;
      let body = text.slice(inc, cut).trim();
      body = body.replace(/```\s*$/, '').trim();
      if (/\bchoose_move\s*\(/.test(body)) {
        cCode = body.endsWith('\n') ? body : body + '\n';
      }
    }
  }
  if (!cCode) {
    throw new Error('模型输出里找不到包含 choose_move(...) 的 C 源码代码块');
  }
  if (!/#include\s*[<"]engine_api\.h[>"]/.test(cCode)) {
    throw new Error('生成的 engine.c 没有 #include "engine_api.h"');
  }
  if (/\bstd::|\bnullptr\b|#include\s*<(iostream|vector|string|algorithm|unordered_map|chrono|cstdint|cstring)>/.test(cCode)) {
    throw new Error('生成的 engine.c 含 C++ 特性（提示词要求纯 C11）');
  }
  cCode = cCode.replace(/\r\n/g, '\n');
  if (!cCode.endsWith('\n')) cCode += '\n';

  // ---- engine.json ----
  let jsonPick = null;
  for (const f of fences) {
    if (f.lang.includes('json')) {
      try {
        const obj = JSON.parse(f.code);
        if (obj && typeof obj === 'object' && typeof obj.model === 'string') {
          jsonPick = { raw: f.code, obj };
          break;
        }
      } catch (e) { /* try next */ }
    }
  }
  if (!jsonPick) {
    for (const f of fences) {
      try {
        const obj = JSON.parse(f.code);
        if (obj && typeof obj === 'object' && typeof obj.model === 'string') {
          jsonPick = { raw: f.code, obj };
          break;
        }
      } catch (e) { /* try next */ }
    }
  }
  if (!jsonPick) {
    const objs = findJsonObjects(text);
    if (objs.length) jsonPick = { raw: objs[0].raw, obj: objs[0].obj };
  }
  if (!jsonPick) {
    throw new Error('模型输出里找不到合法的 engine.json（需包含 "model" 字段的 JSON 对象）');
  }
  const meta = jsonPick.obj;
  if (typeof meta.model !== 'string' || !meta.model.trim()) throw new Error('engine.json 缺少非空的 model 字段');
  if (typeof meta.description !== 'string') meta.description = '';
  if (typeof meta.author !== 'string') meta.author = '';
  const engineJson = {
    model: meta.model.trim(),
    author: meta.author,
    description: meta.description.trim(),
  };

  return { cCode, engineJson, cFromFence, jsonRaw: jsonPick.raw };
}

function main() {
  const args = parseArgs(process.argv.slice(2));
  if (!fs.existsSync(args.promptPath)) fail('找不到提示词文件: ' + args.promptPath);
  const prompt = fs.readFileSync(args.promptPath, 'utf8');

  const cfg = resolveModelConfig();
  const defaultDir = `${slugify(cfg.model)}-${slugify(cfg.thinking) || 'unknown'}`;
  const dirName = validateDirName(args.dir || defaultDir);
  const targetDir = path.join(ENGINES_DIR, dirName);
  const engineC = path.join(targetDir, 'engine.c');
  const engineJson = path.join(targetDir, 'engine.json');

  if (fs.existsSync(targetDir) && fs.readdirSync(targetDir).length > 0) {
    if (!args.force) {
      if (!args.dryRun) {
        if (process.stdin.isTTY) {
          process.stdout.write(`engines/${dirName}/ 已存在且非空，是否覆盖？[y/N] `);
          const buf = Buffer.alloc(64);
          let n = 0;
          try { n = fs.readSync(0, buf, 0, 64, null); } catch (e) { /* ignore */ }
          const ans = buf.slice(0, n).toString('utf8').trim().toLowerCase();
          if (ans !== 'y' && ans !== 'yes') {
            console.log('\n已取消，未修改任何文件。');
            process.exit(1);
          }
        } else {
          fail(`engines/${dirName}/ 已存在且非空。请先询问用户是否覆盖；确认后加 --force 重跑，或指定另一个目录名`);
        }
      }
    }
  }

  console.log(`模型:     ${cfg.provider}/${cfg.model}`);
  console.log(`思考档位: ${cfg.thinking}`);
  console.log(`提示词:   ${path.relative(ROOT, args.promptPath)}`);
  console.log(`目标目录: engines/${dirName}/`);

  const formatInstruction =
    '你是代码生成器，本次任务禁止使用任何工具，只输出最终结果。' +
    '请严格遵循用户的提示词，只输出两个 Markdown 代码块，不要输出任何解释文字：' +
    '第一个用 ```c 包裹完整的 engine.c 源码，第二个用 ```json 包裹完整的 engine.json。' +
    `当前调用信息：provider=${cfg.provider}, model=${cfg.model}, 思考档位=${cfg.thinking}。` +
    'engine.json 的 model 字段请填写实际模型名称、版本与思考档位，格式为 `<模型名称>-<版本> (<思考档位>)`。';

  const piArgs = [
    '-p',
    '--mode', 'text',
    '--provider', cfg.provider,
    '--model', cfg.model,
    '--thinking', cfg.thinking,
    '--no-session',
    '--no-tools',
    '--no-mcp',
    '--no-context-files',
    '--no-skills',
    '--no-prompt-templates',
    '--no-approve',
    '--append-system-prompt', formatInstruction,
    prompt,
  ];

  if (args.dryRun) {
    const preview = ['pi', ...piArgs.slice(0, -1), `<PROMPT.md ${prompt.length} chars>`]
      .map((s) => (/[\s"'`]/.test(s) ? JSON.stringify(s) : s))
      .join(' ');
    console.log('命令(未执行): ' + preview);
    return;
  }

  const env = { ...process.env };
  // 避免子进程继承当前会话的运行期元数据
  delete env.PI_SESSION_ID;
  delete env.PI_SESSION_FILE;
  delete env.PI_REASONING_LEVEL;
  delete env.PI_PROVIDER;
  delete env.PI_MODEL;

  console.log('调用模型中，生成时间可能较长……');
  const started = Date.now();
  const res = spawnSync('pi', piArgs, {
    cwd: ROOT,
    env,
    encoding: 'utf8',
    maxBuffer: 64 * 1024 * 1024,
    timeout: args.timeoutMs,
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  const elapsed = ((Date.now() - started) / 1000).toFixed(1);

  if (res.error) {
    if (res.error.code === 'ETIMEDOUT') {
      fail(`模型子进程超时（${args.timeoutMs}ms，已运行 ${elapsed}s）`);
    }
    fail('无法启动 pi 子进程: ' + res.error.message);
  }

  const stdout = res.stdout || '';
  const stderr = stripAnsi(res.stderr || '').trim();

  const rawPath = path.join(os.tmpdir(), `xiangqi-engine-bench-${dirName}-${Date.now()}.raw.txt`);
  fs.writeFileSync(rawPath, stdout + (stderr ? `\n\n--- STDERR ---\n${stderr}\n` : ''), 'utf8');

  if (res.status !== 0) {
    if (stderr) console.error(stderr.slice(-2000));
    fail(`模型子进程退出码 ${res.status}（耗时 ${elapsed}s）。原始输出: ${rawPath}`);
  }
  if (!stdout.trim()) {
    if (stderr) console.error(stderr.slice(-2000));
    fail(`模型没有返回任何内容（耗时 ${elapsed}s）。原始输出: ${rawPath}`);
  }

  let parsed;
  try {
    parsed = parseOutput(stdout);
  } catch (e) {
    fail(`${e.message}（耗时 ${elapsed}s）。原始输出: ${rawPath}`);
  }

  fs.mkdirSync(targetDir, { recursive: true });
  fs.writeFileSync(engineC, parsed.cCode, 'utf8');
  fs.writeFileSync(engineJson, JSON.stringify(parsed.engineJson, null, 2) + '\n', 'utf8');

  console.log(`生成完成（耗时 ${elapsed}s）`);
  console.log(`  ${path.relative(ROOT, engineC)} (${Buffer.byteLength(parsed.cCode)} 字节)`);
  console.log(`  ${path.relative(ROOT, engineJson)} (model: ${parsed.engineJson.model})`);
  console.log(`  engine.json 描述: ${parsed.engineJson.description || '(空)'}`);
  console.log(`  原始模型输出: ${rawPath}`);

  let compileOk = true;
  if (args.compile) {
    const cc = process.env.CC || 'clang';
    const tmpBin = path.join(os.tmpdir(), `engine-bench-${dirName}-${process.pid}.bin`);
    const cr = spawnSync(
      cc,
      [
        '-O2', '-std=c11',
        '-I', path.join(ROOT, 'src'),
        path.join(ROOT, 'src', 'c-worker.c'),
        path.join(ROOT, 'src', 'rules_c.c'),
        engineC,
        '-o', tmpBin,
        '-lm', '-lpthread',
      ],
      { encoding: 'utf8', timeout: 120000 }
    );
    try { fs.unlinkSync(tmpBin); } catch (e) { /* ignore */ }
    if (cr.error) {
      compileOk = false;
      console.log(`  [警告] 无法运行编译器 ${cc}: ${cr.error.message}`);
    } else if (cr.status !== 0) {
      compileOk = false;
      console.log('  [警告] 编译校验失败（文件已保留，评测会判 0 分）:');
      console.log(String(cr.stderr || cr.stdout || '').trim().split('\n').slice(0, 25).join('\n'));
    } else {
      console.log('  编译校验: 通过');
    }
  }

  if (!compileOk) {
    console.log(`\n评测命令（当前会编译失败）: node src/eval.js --engine ${dirName}`);
    process.exit(1);
  }
  console.log(`\n下一步评测: node src/eval.js --engine ${dirName}`);
}

main();
