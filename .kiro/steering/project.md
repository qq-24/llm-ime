---
inclusion: always
---

# 项目上下文 — LIME 输入法

## 项目结构

- `main.ts` — 核心引擎（LIME 类），LLM 模型加载、拼音匹配、候选生成、长句补全
- `server.ts` — Hono HTTP 服务器 + Named Pipe 服务器，API 路由，词库持久化，请求取消
- `config.ts` — 默认配置（模型路径、拼音方案、模糊音）
- `user_config.ts` — 用户自定义配置（.gitignore 中，当前用 Qwen3.5-2B-Base.Q4_K_M.gguf，模糊音关闭）
- `key.ts` — 密钥生成和验证（SHA-256 哈希存储）
- `start.bat` — 启动脚本（杀旧进程、自动重启、纯英文避免编码问题）
- `setup.bat` — 一键部署脚本
- `rime/` — Rime 输入法集成
  - `llm.schema.yaml` — Rime schema（script_translator + lua_translator + simplifier）
  - `lua/http.c` — Lua C 扩展 DLL 源码（Named Pipe 客户端 + UI Automation 上下文读取）
  - `lua/http.dll` — 编译产物
  - `lua/llm_pinyin.lua` — Rime lua translator（候选词请求、commit 上下文、⚡标记）
  - `lua/fetch_text.lua` — HTTP 请求封装（同步/异步）
  - `lua/json.lua` — 第三方 JSON 库
- `interface/` — Web 前端
- `key_map/` — 拼音映射（全拼、双拼、模糊音）

## 设计决策

- GPU 加速：Vulkan（AMD Radeon 780M 核显），已验证工作
- 通信方式：Named Pipe `\\.\pipe\lime_ime`（不走网络栈，不受 Clash TUN/代理/VPN 影响）。HTTP 服务器保留用于 Web 前端。Rime lua 端通过 http.dll 的 Named Pipe 客户端与服务器通信。
- http.dll：运行时 GetProcAddress 获取 rime.dll 的 lua 函数指针，不链接 rime.dll 避免 ABI 崩溃。Named Pipe 客户端带 3 次重试。后台线程 UI Automation 读取输入框上下文。
- Rime schema：script_translator + dictionary: luna_pinyin 让 abc_segmentor 产生 segment（必须有）。luna_pinyin 作为兜底词典（initial_quality: -1）。simplifier 繁转简。LLM 候选带 ⚡ 标记区分。
- commit 机制：commit_notifier 同步发送（确保上下文在下次 candidates 前更新）。服务器端 commit 只入队列不推理，推理在 single_ci 开始时处理 pending 队列。中间 commit 只 feed 上下文（evaluate），最后一个才生成概率（controlledEvaluate），提速 5-6 倍。
- 候选词限制：server.ts 限制返回最多 9 个
- 长句补全：最多 8 个 token，无匹配时 break 避免空转。输入 < 3 个拼音组或用户还在打字时跳过（skipLongSentence）
- 请求取消：latestRequestId + isCancelled 回调（注意：Rime lua 同步等管道响应期间 isCancelled 不生效，靠 skipLongSentence 替代）
- 打字检测：服务器记住上次 keys，新 keys 是旧 keys 的延伸时 skipLongSentence=true
- 模糊音：user_config.ts 显式关闭（fuzzy: { initial: {}, final: {} }）

## 不要动的代码

- `rime/lua/http.c` 中的 GetProcAddress 方式 — 唯一不崩溃的方式
- `rime/lua/json.lua` — 第三方 JSON 库
- `rime/llm.schema.yaml` 中必须有 script_translator + dictionary: luna_pinyin
- `main.ts` 中 Lock 类 — commit 用 lock()，single_ci 用 acquire()
- `main.ts` 中 pending commit 的处理顺序 — 不能跳过，不能被 isCancelled 取消

## 工作流偏好

- 项目在 Windows 文件系统（D 盘），用 Windows 侧的 deno 运行
- Deno 路径：C:\Users\mingh\.deno\bin\deno.exe
- Rime 配置目录：C:\Users\mingh\AppData\Roaming\Rime\
- Rime 安装目录：C:\Program Files\Rime\weasel-0.17.0\
- 部署后需重启 WeaselServer.exe 才能重新加载 lua
- http.dll 编译：`x86_64-w64-mingw32-gcc -shared -O2 -o http.dll http.c -lole32 -loleaut32 -luuid`
- start.bat 纯英文（避免 GBK 编码问题）
- 用户有 Clash TUN 模式，所有 TCP 流量被拦截，必须用 Named Pipe 通信

## 已知限制

- 通用 LLM 做输入法的根本局限：token 粒度与字粒度不匹配，准确率不如商业输入法（搜狗/微信等用专门的拼音→汉字翻译模型 + 几十亿条词频数据）
- base 模型比 instruct 模型更适合输入法（纯续写 vs 回答问题），但 2B base 仍然不够准
- 首字母缩写输入（如 gj→感觉）依赖上下文，准确率有限
- 长输入时长句补全仍有延迟（每个 token 一次 GPU 推理）
- UI Automation 上下文读取不是所有应用都支持
- 快速输入时 pending commit 处理会增加首次候选延迟

## 模型测试记录

- Qwen3.5-0.8B-UD-Q4_K_XL（instruct）：太蠢，"我想吃"+fan 不出"饭"
- Qwen3.5-2B-UD-Q4_K_XL（instruct）：稍好，"饭"排第一(0.51)，但口语识别差（"真服了"→"振幅了"）
- Qwen3.5-4B-UD-Q4_K_XL（instruct）：反而更差，"我想吃"+fan "饭"不在列表
- Qwen3.5-2B-Base.Q4_K_M（base）：最好，"饭"排第一(0.60)，续写更自然。当前使用。
- 结论：base 模型 > instruct 模型用于输入法；更大不一定更好（instruct 训练会损害续写能力）

## 开发日志

### 2026-03-30 10:00 初始配置
- 安装 Deno 2.7.9、项目依赖、Vulkan GPU 加速、HTTPS 支持、前端构建

### 2026-03-30 10:50 lime-usability spec
- 词库持久化、请求取消、模型切换、setup.bat、start.bat

### 2026-03-30 11:00 Rime 集成
- 失败方案：io.popen 弹窗、PowerShell 慢、VBS 弹窗、silent_http.exe 引号问题、dllimport ABI 崩溃
- 成功方案：GetProcAddress 动态获取 lua 符号
- 修复：abc_segmentor 需要 dictionary、候选词数量限制、simplifier 繁转简

### 2026-03-30 14:00 通信层重构
- WinHTTP 被 Clash TUN 拦截（2 秒超时 + 失败）
- Named Pipe 方案：不走网络栈，完全免疫代理/VPN/TUN
- 修复 EPIPE 崩溃、管道协议（\0 结束标记）、连接重试

### 2026-03-30 15:00 性能优化
- commit 改为队列模式：不阻塞 candidates 请求
- pending commit 合并优化：中间只 feed 上下文，最后一个才生成概率（1046ms→179ms）
- commit_notifier 同步确保上下文顺序
- start.bat 自动重启 + 杀旧进程

### 2026-03-30 18:00 智能度优化
- 模型换回 Qwen3.5-2B（0.8B 太蠢）
- 修复模糊音默认开启问题（c→che）
- UI Automation 后台线程读取输入框上下文
- LLM 候选 ⚡ 标记区分词典兜底

### 2026-03-30 19:00 性能审查与优化
- 发现核心问题：isCancelled 在同步管道请求期间永远不生效（Rime lua 阻塞等响应）
- P1 修复：服务器端 isTyping 检测（keys 在增长时 skipLongSentence=true），跳过 800-1600ms 的长句补全
- P2 修复：commit_notifier 改 async 不阻塞上屏，去掉 translator.func 中重复的 had_select_text 提交
- P3 修复：管道等待超时从 3 秒降到 500ms
- P4 合并 pending commit 方案因 API 兼容问题回退，保留逐个处理（中间只 evaluate，最后才 controlledEvaluate）

### 2026-03-30 19:30 模型对比测试
- 测试 4 个模型：0.8B instruct / 2B instruct / 4B instruct / 2B base
- 结论：base 模型远优于 instruct 模型用于输入法
- 最终选择 Qwen3.5-2B-Base.Q4_K_M.gguf
- luna_pinyin 词典开启 sentence+completion 作为兜底（initial_quality: 0.5）

### 2026-03-30 21:22 lime-critical-fixes 执行
- 修复 async_request 缺少 \0 结束标记（commit 请求终于能到达服务端）
- 修复 realloc 失败处理（变量遮蔽 bug 一并修复）
- 候选词排序改为按 pinyin.length 分组后组内按 score 降序（LLM 概率信息不再丢失）
- 用户词概率从 0 改为 0.01，checkAddUserWord 增加联合概率过滤
- isCancelled 时不再向 longSentenceCache 写入空 Map
- Named Pipe commit 补全自动学习逻辑（提取 commitAndLearn 公共函数）
- 新增 tokenTextCache 预计算缓存，filterByPinyin 不再重复调用 detoken
- llm_pinyin.lua 密钥改回占位符
- 创建 .kiro/INTENT.md 记录设计决策
