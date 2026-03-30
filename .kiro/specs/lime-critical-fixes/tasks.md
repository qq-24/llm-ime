# lime-critical-fixes — 任务列表

- [x] Task 1: 修复 async_request \0 结束标记（R2）
  - 目标：让异步管道请求包含 \0 结束标记，服务端能正确接收 commit
  - 涉及文件：rime/lua/http.c
  - 修改说明：
    - L145（memcpy 之后）加一行：`req[written + body_len] = '\0';`
    - L149 改为：`d->len = (DWORD)(written + body_len + 1);`
  - 测试要点：修改后需重新编译 http.dll（`x86_64-w64-mingw32-gcc -shared -O2 -o http.dll http.c -lole32 -loleaut32 -luuid`），验证 commit 请求能到达服务端

- [x] Task 2: 修复 realloc 失败处理（R7）
  - 目标：realloc 失败时安全退出，不崩溃
  - 涉及文件：rime/lua/http.c
  - 修改说明：
    - L107 改为用临时变量：`char *tmp = (char*)realloc(resp, total + chunk + 1); if (!tmp) { free(resp); pL_pushnil(L); pL_pushstring(L, "out of memory"); return 2; } resp = tmp;`
  - 测试要点：正常响应仍能正确读取

- [x] Task 3: 修复候选词排序（R1）
  - 目标：按 pinyin.length 分组后组内按 score 降序
  - 涉及文件：main.ts
  - 修改说明：
    - L684 `c.sort((a, b) => b.pinyin.length - a.pinyin.length)` 改为 `c.sort((a, b) => b.pinyin.length - a.pinyin.length || b.score - a.score)`
  - 测试要点：输入 "shi" 时，同为 1 个拼音的候选词应按概率排序（"是" 概率高排前面）；长词仍排在短词前面

- [x] Task 4: 修复用户词概率 + 准入过滤（R3）
  - 目标：用户词有合理概率，不被全量重置为 0；过滤模型已能预测的词
  - 涉及文件：main.ts
  - 修改说明：
    - L355：`this.last_result.set(token_id, 0)` → `this.last_result.set(token_id, 0.01)`
    - L389-391：循环体内 `this.last_result?.set(i, 0)` → `this.last_result?.set(i, 0.01)`
    - L589：`r.set(ntk, 0)` → `r.set(ntk, 0.01)`
    - checkAddUserWord（L322-332）：在 `return true` 前增加逻辑——获取 last_result，遍历 ts（token 序列），计算联合概率（各 token 在 last_result 中概率的连乘），若 > 0.1 返回 false
  - 测试要点：用户词应出现在候选列表中且排名合理；常见词（如"什么"）不应被加入用户词库

- [x] Task 5: 修复 isCancelled 缓存污染（R4）
  - 目标：isCancelled 时不向 longSentenceCache 写入空 Map
  - 涉及文件：main.ts
  - 修改说明：
    - L594-598（首个 token 入缓存处）：在 `if (this.longSentenceCache.length === 0)` 块内，select 调用前加 `if (isCancelled?.()) return { candidates: [] };`，然后 select 的 nextResult 直接用 `await addToken(token_id)`（去掉三元表达式）
    - L621-627（循环体内 select 调用处）：同样在 select 前加 `if (isCancelled?.()) return { candidates: [] };`，nextResult 直接用 `await addToken(first[0])`
  - 测试要点：快速连续输入后，下一次长句补全仍能正常工作

- [x] Task 6: Named Pipe commit 补全自动学习（R5）
  - 目标：Pipe 路径的 commit 与 HTTP 路径行为一致
  - 涉及文件：server.ts
  - 修改说明：
    - 将 HTTP commit 路由（L128-168）中 commitAsync 内的学习逻辑提取为独立 async 函数 `commitAndLearn(text: string, shouldUpdate: boolean, isNew: boolean)`，包含 commit 调用 + checkAddUserWord + addUserWord + 写文件 + userWordsSet 维护
    - HTTP commit 路由改为调用 `commitAndLearn(text, shouldUpdate, isNew)`
    - Pipe commit 处理（L275-280）改为调用 `commitAndLearn(text, update, isNew).catch(e => console.error("pipe commit:", e))`
  - 测试要点：通过 Pipe 提交新词后，该词应出现在 preload_word.txt 中且下次输入时可用

- [x] Task 7: filterByPinyin detoken 缓存（R6）
  - 目标：消除重复 detoken 调用，预计算 token→文本缓存
  - 涉及文件：main.ts
  - 修改说明：
    - 构造函数中，遍历所有 token 建立 token_pinyin_map 的循环里，同时建立 `this.tokenTextCache = new Map<ExToken, string>()`，每个 token_id 存入 `model.detokenize([token_id])` 的结果
    - addUserWord 中，建立虚拟 token 后，将 `this.model.detokenize(ts)` 的结果存入 tokenTextCache
    - filterByPinyin 内 L415 `const token = this.detoken([token_id])` 改为 `const token = this.tokenTextCache.get(token_id)`（需处理 undefined 情况，fallback 到 this.detoken）
    - filterByPinyin 内 L429 `token: this.detoken([token_id])` 改为 `token: token`（复用上面的变量）
  - 测试要点：候选词内容不变；启动时间可能略增（预计算缓存），但每次按键延迟应降低

- [x] Task 8: 密钥占位符修复（R8）
  - 目标：llm_pinyin.lua 中 key 为占位符，setup.bat 能正确替换
  - 涉及文件：rime/lua/llm_pinyin.lua
  - 修改说明：
    - L4 `local key = "GG5MREnciQt17G2GwKxK8LldZIRkSVkDayO8maQbQPY"` 改为 `local key = "你的密钥"`
  - 测试要点：setup.bat 运行后 Rime 目录中的 llm_pinyin.lua 密钥被正确替换

- [x] Task 9: 更新 INTENT.md
  - 目标：记录本次修复的设计决策
  - 涉及文件：.kiro/INTENT.md
  - 修改说明：创建或追加以下内容：
    - 候选词排序策略：按 pinyin.length 分组，组内按 score 降序
    - 用户词概率策略：baseline 0.01，commit 后不全量重置为 0
    - Named Pipe 管道协议：所有请求必须以 \0 结尾
    - 自动学习：HTTP 和 Pipe 两条路径必须保持一致
    - llm_pinyin.lua 中 key 必须是占位符 `你的密钥`
  - 测试要点：无

## 手动验证清单

- 编译 http.dll 后部署到 Rime 目录，重启 WeaselServer，验证选词上屏后 LLM 上下文正确更新（候选词质量随输入改善）
- 快速连续输入长拼音串，验证长句补全不会因缓存污染失效
- 通过 Rime 输入法打字并选词，验证新词被自动学习（检查 preload_word.txt）
- 运行 setup.bat，验证密钥被正确注入到 Rime 目录的 llm_pinyin.lua 中
