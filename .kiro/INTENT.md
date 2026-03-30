# LIME 输入法 — 设计意图

## 候选词排序策略
按 pinyin.length 分组（长词优先展示），组内按 LLM 概率 score 降序。这是有意设计，不要改回纯长度排序。

## 用户词概率策略
用户词在 last_result 中的 baseline 概率为 0.01，不为 0。commit 后不全量重置用户词概率为 0，而是设为 0.01。checkAddUserWord 会过滤模型已能高概率预测的词（联合概率 > 0.1）。

## Named Pipe 管道协议
所有请求（同步 l_request 和异步 l_async_request）必须以 \0 结尾。服务端依赖 \0 作为消息边界。

## 自动学习
HTTP 和 Named Pipe 两条路径必须保持一致的学习逻辑，统一通过 commitAndLearn 函数处理。

## 密钥管理
rime/lua/llm_pinyin.lua 中 key 必须是占位符 `你的密钥`，真实密钥由 setup.bat 在部署时注入。不要在源码中存储真实密钥。

## 模型选择
base 模型优于 instruct 模型用于输入法（纯续写 vs 回答问题）。当前使用 Qwen3.5-2B-Base.Q4_K_M.gguf。

## GPU 策略
Vulkan 加速（AMD Radeon 780M 核显）。

## 通信安全
Named Pipe 不走网络栈，不受 Clash TUN/代理/VPN 影响。HTTP 服务器保留用于 Web 前端。通信过程为明文，不要暴露在公网。
