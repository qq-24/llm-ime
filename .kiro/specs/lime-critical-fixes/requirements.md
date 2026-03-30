# lime-critical-fixes — 需求文档

## 功能概述

修复 LIME 输入法的 8 个严重问题，涵盖候选词排序、通信协议、用户词库、缓存污染、自动学习、性能和部署。

## Requirements

### R1: 候选词排序恢复 LLM 概率信息
- 描述：single_ci 最终排序不应完全丢弃 LLM 概率，应按 pinyin.length 分组后组内按 score 降序
- 验收标准：
  - [ ] 相同 pinyin.length 的候选词按 score 降序排列
  - [ ] 不同 pinyin.length 的候选词仍按 pinyin.length 降序分组（长词优先展示）

### R2: async_request 补全 \0 结束标记
- 描述：http.c 中 l_async_request 构建的管道请求缺少 \0 结束标记，导致服务端无法识别消息边界，所有异步 commit 被静默丢弃
- 验收标准：
  - [ ] l_async_request 发送的数据包含 \0 结束标记
  - [ ] 服务端能正确接收并处理异步 commit 请求

### R3: 用户词概率合理化 + 准入过滤
- 描述：用户词概率不应为 0，应有合理的 baseline；checkAddUserWord 应过滤模型已能高概率预测的词
- 验收标准：
  - [ ] 用户词在 last_result 中的概率为非零值（0.01）
  - [ ] commit 后 userTokens 概率不被全量重置为 0
  - [ ] 长句补全路径中 userTokens 概率不被重置为 0
  - [ ] checkAddUserWord 对模型已能预测的词返回 false

### R4: isCancelled 时不污染 longSentenceCache
- 描述：isCancelled 为 true 时不应将空 Map 写入 longSentenceCache
- 验收标准：
  - [ ] isCancelled 为 true 时 select() 不被调用
  - [ ] 快速连续输入后长句补全仍正常工作

### R5: Named Pipe commit 补全自动学习逻辑
- 描述：Pipe 路径的 commit 处理应与 HTTP 路径一致，包含 checkAddUserWord → addUserWord → 写文件的完整流程
- 验收标准：
  - [ ] 通过 Named Pipe 提交的新词能被自动学习并持久化
  - [ ] 与 HTTP 路径使用相同的学习逻辑（无代码重复）

### R6: filterByPinyin 消除重复 detoken + 预计算缓存
- 描述：filterByPinyin 中同一 token_id 不应调用两次 detoken；构造函数中应预计算 token→文本映射
- 验收标准：
  - [ ] filterByPinyin 中每个 token_id 只调用一次 detoken（或直接查缓存）
  - [ ] 构造函数中建立 token_id → detokenize 文本的缓存 Map

### R7: http.c realloc 失败处理
- 描述：l_request 中 realloc 失败时应安全处理，不崩溃
- 验收标准：
  - [ ] realloc 返回 NULL 时释放原指针并返回错误
  - [ ] 不会因内存不足导致进程崩溃

### R8: setup.bat 密钥替换逻辑修复
- 描述：llm_pinyin.lua 中的 key 应为占位符，确保 setup.bat 的替换逻辑能命中
- 验收标准：
  - [ ] llm_pinyin.lua 中 key 值为占位符 `你的密钥`
  - [ ] 运行 setup.bat 后密钥被正确替换为生成的值

## 意图更新

以下内容需要 main agent 写入 .kiro/INTENT.md：
- 候选词排序策略：按 pinyin.length 分组，组内按 score 降序。这是有意设计，不要改回纯长度排序
- 用户词概率策略：baseline 0.01，不为 0。commit 后不全量重置用户词概率
- Named Pipe 管道协议：所有请求（同步和异步）必须以 \0 结尾
- 自动学习：HTTP 和 Pipe 两条路径必须保持一致的学习逻辑
- llm_pinyin.lua 中 key 必须是占位符 `你的密钥`，真实密钥由 setup.bat 注入
