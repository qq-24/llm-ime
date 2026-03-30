# LIME 输入法全流程代码审查报告

审查日期：2026-03-30
审查目标：性能优化（降低延迟）+ 准确度提升
项目类型：混合型（Rime 输入法插件 + API 后端 + Web UI）

## 技术栈

- Deno + TypeScript / node-llama-cpp（Vulkan GPU）/ Hono / Rime（Lua）
- 模型：Qwen3.5-2B-Base.Q4_K_M.gguf
- 通信：Named Pipe（主路径）+ HTTP（Web 前端）

## 审查统计

- 审查模块数：7
- 🔴 严重问题：8 个（已核实）
- 🟡 体验问题：13 个
- 🔵 优化建议：14 个

## 参考的项目意图（project.md）

以下设计标记为"有意为之"，不算问题：
- Lock 类实现（commit 用 lock()，single_ci 用 acquire()）
- pending commit 处理顺序（不能跳过，不能被 isCancelled 取消）
- http.c 中 GetProcAddress 方式
- 模糊音关闭（user_config.ts 显式关闭）
- skipLongSentence 替代 isCancelled（已知 Rime lua 同步等管道期间 isCancelled 不生效）
- isTyping 检测（keys 在增长时 skipLongSentence=true）

---

## 🔴 严重问题（必须修复）

### [1] 候选词排序完全丢弃 LLM 概率信息

- 模块：推理引擎
- 触发方式：每次 single_ci 返回候选列表
- 用户感受：输入 "shi"，概率最高的"是"(0.3) 排在概率极低的"事实上"(0.001) 后面，仅因为后者消耗了更多拼音
- 根因：main.ts:687 `c.sort((a, b) => b.pinyin.length - a.pinyin.length)` 在 return 前对整个候选数组按拼音长度降序排列，完全覆盖了 filterByPinyin 中建立的概率顺序
- 修复方案：分组排序——按 pinyin.length 分组，组内按 score 降序（用户决策 1=a）
- 涉及文件：main.ts

### [2] async_request 缺少 \0 结束标记，所有异步 commit 被服务端静默丢弃

- 模块：Rime 桥接层
- 触发方式：用户每次选词上屏（commit 走异步管道请求）
- 用户感受：LLM 上下文永远不会被更新，候选词质量不会随打字改善
- 根因：http.c l_async_request（约第131行）构建请求体时没有写入 `req[written + body_len] = '\0'`，且 `d->len` 不含 +1。服务端 server.ts 依赖 \0 作为消息边界（`buf.indexOf("\0")`），找不到 \0 就不处理
- 对比：同步 l_request（第76行）正确写入了 \0
- 修复方案：技术修复——l_async_request 中加两行：写入 \0 + len 加 1
- 涉及文件：rime/lua/http.c

### [3] 用户词概率为 0 + checkAddUserWord 过于宽松

- 模块：用户词库 + 推理引擎
- 触发方式：添加任何用户词后，输入该词的拼音
- 用户感受：用户词在候选列表中排名极低甚至不可见；模型本来能预测的常见词变成用户词后概率反而变成 0
- 根因：main.ts:355 `this.last_result.set(token_id, 0)`；main.ts:389-391 每次 commit 后全量重置为 0；main.ts:330 checkAddUserWord 有 todo 注释但未实现过滤
- 修复方案：固定 baseline 概率 0.01 + 准入过滤（模型联合概率 > 0.1 的不加入）（用户决策 2=a）
- 涉及文件：main.ts

### [4] isCancelled 后写入空 Map 污染 longSentenceCache

- 模块：推理引擎
- 触发方式：用户快速连续输入，前一次 single_ci 被取消
- 用户感受：下一次输入时长句补全失效，只能得到单字/短词候选，直到 commit 清空缓存
- 根因：main.ts:362 和 375 两处 `isCancelled?.() ? new Map() : await addToken(...)` 后仍调用 select() 将空 Map 写入 longSentenceCache
- 修复方案：技术修复——isCancelled 为 true 时直接 return，不调用 select()
- 涉及文件：main.ts

### [5] Named Pipe commit 缺少用户词自动学习

- 模块：HTTP/Pipe 服务
- 触发方式：通过 Named Pipe 提交选词（Rime 主要使用路径）
- 用户感受：打过的新词下次还是没有
- 根因：server.ts:218-222 Pipe 的 commit 只调用 `commit(text, update, isNew).catch(...)`，丢弃返回值，无后续学习逻辑。对比 HTTP 路径 server.ts:120-148
- 修复方案：技术修复——提取公共函数，Pipe 路径复用 HTTP 路径的学习逻辑
- 涉及文件：server.ts

### [6] filterByPinyin 重复调用 detoken（无缓存）

- 模块：推理引擎
- 触发方式：每次用户按键触发 single_ci
- 用户感受：每次按键延迟增加
- 根因：main.ts filterByPinyin 内约第415行和第428行对同一 token_id 各调用一次 `this.detoken([token_id])`，detoken 内部调用 model.detokenize 无缓存
- 修复方案：技术修复——复用第一次 detoken 结果 + 构造函数预计算 token→文本缓存
- 涉及文件：main.ts

### [7] http.c realloc 失败未处理

- 模块：Rime 桥接层
- 触发方式：系统内存不足时读取大响应体
- 用户感受：输入法进程崩溃
- 根因：http.c l_request 读响应循环中 `resp = (char*)realloc(resp, total + chunk + 1)` 返回 NULL 时原指针丢失，后续 memcpy 写入 NULL 指针
- 修复方案：技术修复——realloc 前保存原指针，失败时 free 并返回错误
- 涉及文件：rime/lua/http.c

### [8] setup.bat 密钥替换逻辑失效

- 模块：部署
- 触发方式：新用户运行 setup.bat
- 用户感受：Rime 端密钥与服务端不匹配，输入法完全无法工作
- 根因：setup.bat:79 用 PowerShell 替换占位符 `你的密钥`，但 llm_pinyin.lua:4 当前存储的是真实密钥字符串，替换不会命中
- 修复方案：llm_pinyin.lua 中 key 改回占位符 `你的密钥`（用户决策 4=a）
- 涉及文件：rime/lua/llm_pinyin.lua, setup.bat

---

## 🟡 体验问题（建议修复）

### [9] get_context 首次按键必定失败

- 模块：Rime 桥接层
- 根因：http.c l_get_context 首次调用启动后台线程但立即返回 nil（缓存为空），context_initialized 保持 false
- 修复方案：translator.init 时预取一次上下文，或检测到 ctx_cached 有值时置 context_initialized
- 涉及文件：llm_pinyin.lua, http.c

### [10] commit 后 Lua 端缓存不失效

- 模块：Rime 桥接层
- 根因：llm_pinyin.lua commit_notifier 回调中未清空 cached_input 和 cached_candidates
- 修复方案：commit_notifier 回调中清空缓存
- 涉及文件：llm_pinyin.lua

### [11] 长词优先阈值 0.9 偏高

- 模块：推理引擎
- 根因：main.ts filterByPinyin 中阈值 0.9 意味着只有首选不够确定时才启用长词优先
- 修复方案：综合考虑长词联合概率与短词概率比较
- 涉及文件：main.ts

### [12] config.ts 默认配置与最佳配置脱节

- 模块：配置
- 根因：config.ts 无 modelPath（用默认 0.6B）+ 模糊音全开，而实际最佳是 2B-Base + 模糊音关闭
- 修复方案：更新 config.ts 默认值为当前最佳配置
- 涉及文件：config.ts

### [13] tryOmitContext 重编码开销

- 模块：推理引擎
- 根因：detokenize 整个序列 → 重新 tokenize → clearHistory → controlledEvaluate，期间 modelEvalLock 阻塞用户输入
- 修复方案：考虑缩小 contextSize 到 2048
- 涉及文件：main.ts 或 config.ts

### [14] longSentenceCache 验证不匹配时只打日志不恢复

- 模块：推理引擎
- 根因：main.ts:524-531 检测到不匹配只 console.error 但继续执行
- 修复方案：不匹配时清空缓存重新计算
- 涉及文件：main.ts

### [15] addUserWord 中 pys[0] 未做空检查

- 模块：拼音索引
- 根因：main.ts addUserWord 中 `for (const fp of pys[0])` 当 pys 为空时 TypeError
- 修复方案：加 `if (pys.length === 0) return`
- 涉及文件：main.ts

### [16] unIndexedZi 跳过多音字

- 模块：拼音索引
- 根因：main.ts 中 `if (pys.length === 1)` 跳过了多音字的兜底处理
- 修复方案：移除 pys.length === 1 限制
- 涉及文件：main.ts

### [17] Ollama 模型加载静默失败

- 模块：配置
- 根因：load_from_ollama.ts 三层 try-catch 全部 console.error + return undefined
- 修复方案：加载失败时抛出异常或醒目提示
- 涉及文件：utils/load_from_ollama.ts

### [18] 服务未启动时阻塞 1.5 秒

- 模块：Rime 桥接层
- 根因：http.dll 同步重试 3×(500+10)ms
- 修复方案：快速失败 + 提示候选词"⚠ LLM 服务未连接"（用户决策 3=a）
- 涉及文件：http.c, llm_pinyin.lua

### [19] Rime 端请求失败无错误反馈

- 模块：Rime 桥接层
- 根因：llm_pinyin.lua 请求失败时候选词为空，无法区分错误类型
- 修复方案：不同错误返回不同提示候选词（用户决策 5=a）
- 涉及文件：http.c, llm_pinyin.lua

### [20] 模型文件缺失时无友好提示

- 模块：配置
- 根因：start.bat 直接启动，模型不存在时 node-llama-cpp 抛出底层 C++ 异常
- 修复方案：前置检查模型文件存在性
- 涉及文件：server.ts 或 start.bat

### [21] async_request 线程数无上限

- 模块：Rime 桥接层
- 根因：http.c l_async_request 每次 CreateThread 无限制
- 修复方案：限制最大并发线程数或使用线程池
- 涉及文件：http.c

---

## 🔵 优化建议

### [22] 构造函数预计算 token→文本缓存
- 涉及文件：main.ts

### [23] tryMatch 内 kl 数组预构建
- 涉及文件：key_map/pinyin/keys_to_pinyin.ts

### [24] 考虑 MoE 模型（如 Qwen3-1.7B-A0.6B）
- 说明：激活参数量 0.6B 推理速度快，总参数量 1.7B 知识容量更大。需确认 node-llama-cpp 对 MoE GGUF 的支持

### [25] contextSize 尝试缩小到 2048
- 涉及文件：config.ts

### [26] 初始 prompt 实验对比
- 说明：当前 "下面的内容主题多样" 偏百科风格，可测试空 prompt 或 "聊天记录：" 等
- 涉及文件：main.ts

### [27] 根据应用窗口动态切换 pre_context
- 说明：UI Automation 能获取窗口信息，微信→"聊天记录："，浏览器→"搜索："
- 涉及文件：main.ts

### [28] verifyKey 结果缓存
- 说明：启动时将 key.txt 哈希加载到内存，主要影响 Web 前端路径
- 涉及文件：key.ts

### [29] Named Pipe 补充 inputLog 统计
- 涉及文件：server.ts

### [30] userTokensFirstIndex 死代码移除
- 涉及文件：main.ts

### [31] arrayLimtPush 改用 splice
- 涉及文件：server.ts

### [32] 考虑更高精度量化 Q5_K_M
- 说明：780M 核显共享内存可分配 4-8GB，2B 模型 Q5_K_M 约 1.8GB 有空间

### [33] addUserWord 长度上限
- 涉及文件：main.ts

### [34] README 模型下载改为单文件下载
- 涉及文件：README.md

### [35] filterByPinyin 内增加 isCancelled 检查点
- 涉及文件：main.ts

---

## UX 修复决策记录

- 决策 1（排序策略）：方案 a — 分组排序
- 决策 2（用户词概率）：方案 a — 固定 baseline + 准入过滤
- 决策 3（服务未启动反馈）：方案 a — 快速失败 + 提示候选词
- 决策 4（密钥注入）：方案 a — llm_pinyin.lua 改回占位符
- 决策 5（错误反馈）：方案 a — 不同错误返回不同提示候选词

---

## 预计改进效果

修复 [1] 排序 + [3] 用户词概率后：候选词排序质量质的提升，LLM 概率优势体现，用户词有效参与竞争。

修复 [2] async \0 后：commit 上下文正确传递，LLM 基于实际输入历史预测，候选词质量随打字持续改善。

修复 [4] 缓存污染 + [5] Pipe 学习后：长句补全和用户词学习在主要使用路径上恢复正常。

修复 [6] detoken 缓存后：每次按键延迟降低（减少重复 model.detokenize 调用）。

修复 [8] 密钥 + [18][19] 错误反馈后：新用户首次部署成功率大幅提升，异常场景可自行排查。
