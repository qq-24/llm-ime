---
inclusion: always
---

# 项目上下文 — LIME 输入法

## 项目结构

- `main.ts` — 核心引擎（LIME 类），LLM 模型加载、拼音匹配、候选生成、长句补全
- `server.ts` — Hono HTTP/HTTPS 服务器，API 路由（/candidates, /commit 等），词库持久化，请求取消机制
- `config.ts` — 默认配置（模型路径、拼音方案、模糊音）
- `user_config.ts` — 用户自定义配置（.gitignore 中，当前用 Qwen3.5-0.8B-UD-Q4_K_XL.gguf）
- `key.ts` — 密钥生成和验证（SHA-256 哈希存储）
- `gen_cert.ts` — 自签名 TLS 证书生成（openssl / PowerShell）
- `setup.bat` — 一键部署脚本（依赖安装、密钥生成、Rime 配置、开机自启）
- `start.bat` — 一键启动脚本（最小化窗口运行服务器）
- `rime/` — Rime 输入法配置（llm.schema.yaml + lua 脚本 + http.dll C 扩展）
- `interface/` — Web 前端（Vite + dkh-ui，demo/统计/上下文页面）
- `key_map/` — 拼音映射（全拼、双拼、模糊音）
- `utils/` — 工具函数（Ollama 模型加载、拼音匹配）

## 设计决策

- GPU 加速：默认 Vulkan（AMD Radeon 780M 核显）
- 通信安全：支持 HTTPS 自签名证书（cert.pem/key.pem），当前用 HTTP（证书未配置）
- Rime 集成：http.dll（Lua C 扩展）用 WinHTTP API 在进程内发 HTTP 请求，零弹窗。运行时通过 GetProcAddress 获取 rime.dll 中的 lua 函数指针，不链接 rime.dll 避免 ABI 崩溃。commit 请求异步 fire-and-forget，candidates 请求同步。
- Rime schema：需要 script_translator + dictionary: luna_pinyin 让 abc_segmentor 正常产生 segment，lua_translator 才会被调用。simplifier filter 繁转简。
- 候选词限制：server.ts 限制返回最多 9 个候选词，避免 Rime lua 端解析巨大 JSON 卡死
- 词库持久化：commit 时自动追加新词到 preload_word.txt，先占位 Set 防竞态，写文件成功后才加入内存
- 请求取消：latestRequestId 递增计数器 + isCancelled 回调，single_ci 中 4 个检查点（acquire 后、filterByPinyin 后、IIFE 后、长句循环内）
- 打包方式：bat 脚本部署，不用 deno compile（node-llama-cpp 有 native addon 不兼容）

## 不要动的代码

- `main.ts` 中 Lock 类和 modelEvalLock 的使用方式 — commit 加锁，single_ci 只 acquire
- `rime/lua/json.lua` — 第三方 JSON 库，不要修改
- `rime/lua/http.c` 中的 GetProcAddress 方式 — 这是唯一不崩溃的方式，不要改回 __declspec(dllimport) 链接 rime.dll
- `rime/llm.schema.yaml` 中必须有 script_translator + dictionary: luna_pinyin — 没有它 abc_segmentor 不产生 segment，lua_translator 不会被调用

## 工作流偏好

- 项目在 Windows 文件系统（D 盘），用 Windows 侧的 deno 运行
- Deno 路径：C:\Users\mingh\.deno\bin\deno.exe
- npm registry：npmmirror（deno.lock 锁定），网络不稳定时多重试几次
- Rime 配置目录：C:\Users\mingh\AppData\Roaming\Rime\（lua/ 子目录放 lua 脚本和 http.dll）
- Rime 安装目录：C:\Program Files\Rime\weasel-0.17.0\
- 部署命令：WeaselDeployer.exe /deploy（部署后需重启 WeaselServer.exe 才能重新加载 lua）
- http.dll 编译：WSL 中用 x86_64-w64-mingw32-gcc -shared -O2 -o http.dll http.c -lwinhttp
- 每次代码改动后 git commit

## 开发日志

### 2026-03-30 10:00 初始配置
- 安装 Deno 2.7.9、项目依赖（195 packages）
- 启用 Vulkan GPU 加速
- 添加 HTTPS 自签名证书支持（server.ts + gen_cert.ts + rime lua 端）
- 生成 TLS 证书（WSL openssl）
- 构建前端 interface

### 2026-03-30 10:50 lime-usability spec 执行
- Task 1: 词库持久化 — commit 时自动保存新词到 preload_word.txt
- Task 2: 请求取消机制 — latestRequestId + isCancelled 回调
- Task 3: 模型切换到 Qwen3.5-2B-UD-Q4_K_XL.gguf
- Task 4: setup.bat 一键部署脚本
- Task 5: start.bat 一键启动脚本

### 2026-03-30 11:00 Rime 集成调试
- 问题：io.popen/os.execute 在 Windows 上弹 cmd 黑窗口，且同步阻塞卡死输入
- 尝试失败：PowerShell（冷启动慢）、VBS 包装器（os.execute 仍弹窗）、silent_http.exe GUI subsystem（io.popen 引号解析失败）
- 尝试失败：http.dll 用 __declspec(dllimport) 链接 rime.dll → ABI 不兼容导致 WeaselServer.exe 崩溃
- 最终方案：http.dll 用 GetProcAddress 运行时获取 lua 函数指针，不链接 rime.dll，零弹窗
- 问题：删除 translator/dictionary 配置后 abc_segmentor 不产生 segment → translator.func 不被调用
- 修复：加回 script_translator + dictionary: luna_pinyin
- 问题：服务器返回几百个候选词（58KB-86KB JSON）导致 lua 解析卡死
- 修复：server.ts 限制返回最多 9 个候选词

### 2026-03-30 12:50 繁体和稳定性修复
- 加 simplifier + uniquifier filter 解决繁体输出
- HTTP 连接超时从 30s 改为 3s，服务器崩溃时不会长时间卡死
- 模型切换到 Qwen3.5-0.8B（推理更快）
