# lime-critical-fixes — 技术设计

## 架构概览

8 个修复分布在 3 个文件中：main.ts（4 个）、rime/lua/http.c（2 个）、server.ts（1 个）、rime/lua/llm_pinyin.lua + setup.bat（1 个）。修复之间无循环依赖，但 R2（async \0）应最先修复，因为它影响所有后续功能的可测试性。

## 详细设计

### R1: 候选词排序

- 文件：main.ts
- 当前逻辑：L684 `c.sort((a, b) => b.pinyin.length - a.pinyin.length)` 纯按拼音长度降序，完全覆盖概率信息
- 修改方案：改为两级排序——先按 pinyin.length 降序，相同长度时按 score 降序：
  `c.sort((a, b) => b.pinyin.length - a.pinyin.length || b.score - a.score)`

### R2: async_request \0 结束标记

- 文件：rime/lua/http.c
- 当前逻辑：l_async_request（L128-155）构建请求时，L145 memcpy body 后没有写入 \0，L149 `d->len = written + body_len` 不含 \0
- 修改方案：L145 之后加一行 `req[written + body_len] = '\0';`，L149 改为 `d->len = (DWORD)(written + body_len + 1);`
- 参考：l_request（L81-82）的正确实现

### R3: 用户词概率合理化

- 文件：main.ts
- 修改点 1（addUserWord，L355）：`this.last_result.set(token_id, 0)` → `this.last_result.set(token_id, 0.01)`
- 修改点 2（commit 后重置，L389-391）：删除 `for (const i of this.userTokens.keys()) { this.last_result?.set(i, 0); }` 这个循环，改为设置 0.01：`for (const i of this.userTokens.keys()) { this.last_result?.set(i, 0.01); }`
- 修改点 3（addToken 内，L589）：`for (const ntk of this.userTokens.keys()) r.set(ntk, 0);` → `for (const ntk of this.userTokens.keys()) r.set(ntk, 0.01);`
- 修改点 4（checkAddUserWord，L322-332）：在 `return true` 之前增加过滤逻辑——用 model.tokenizer 将词拆为 token 序列，检查 last_result 中这些 token 的联合概率（连乘），若 > 0.1 则返回 false（模型已能预测，不需要加入用户词库）

### R4: isCancelled 缓存污染

- 文件：main.ts
- 修改点 1（L594-598，首个 token 入缓存）：在 select 调用前检查 isCancelled，若为 true 直接 return `{ candidates: [] }`，不调用 select
- 修改点 2（L621-627，循环体内）：select 调用前的 nextResult 计算中，去掉三元表达式 `isCancelled?.() ? new Map() : await addToken(first[0])`，改为先检查 isCancelled，若为 true 直接 return `{ candidates: [] }`，否则 `await addToken(first[0])` 并传给 select

### R5: Pipe commit 自动学习

- 文件：server.ts
- 当前逻辑：HTTP commit（L128-168）有完整的 commitAsync 包含 checkAddUserWord → addUserWord → 写文件；Pipe commit（L275-280）只调用 `commit(text, update, isNew).catch(...)`
- 修改方案：将 HTTP 路径中 commitAsync 内的学习逻辑提取为独立函数 `commitAndLearn(text, shouldUpdate, isNew)`，HTTP 和 Pipe 路径都调用这个函数

### R6: detoken 缓存

- 文件：main.ts
- 修改点 1（构造函数，索引构建循环中）：在遍历所有 token 建立 token_pinyin_map 时，同时建立 `this.tokenTextCache: Map<ExToken, string>`，存储 `token_id → model.detokenize([token_id])` 的结果
- 修改点 2（filterByPinyin 内，L415 和 L429）：将两次 `this.detoken([token_id])` 替换为查 `this.tokenTextCache.get(token_id)`。对于 userTokens（虚拟 token），在 addUserWord 时同步写入 tokenTextCache
- 注意：detoken 对 userTokens 需要展开子 token 再 detokenize，所以 addUserWord 中写入缓存时要用 `this.model.detokenize(ts)` 而非 `this.detoken([token_id])`

### R7: realloc 失败处理

- 文件：rime/lua/http.c
- 当前逻辑：L107 `resp = (char*)realloc(resp, total + chunk + 1)` 直接覆盖原指针
- 修改方案：用临时变量接收 realloc 返回值，NULL 时 free 原指针并返回 Lua nil + 错误信息

### R8: 密钥占位符

- 文件：rime/lua/llm_pinyin.lua
- 当前逻辑：L4 `local key = "GG5MREnciQt17G2GwKxK8LldZIRkSVkDayO8maQbQPY"`（真实密钥）
- 修改方案：改为 `local key = "你的密钥"`
- 注意：setup.bat 中的 PowerShell 替换逻辑已经匹配 `你的密钥`，无需修改 setup.bat

## 影响评估

- R1 排序改动影响所有候选词展示，但改动极小（一行 sort 条件）
- R2 改动 http.c 需要重新编译 http.dll（`x86_64-w64-mingw32-gcc -shared -O2 -o http.dll http.c -lole32 -loleaut32 -luuid`）
- R3 概率改动影响用户词排名，需要验证不会导致用户词过度排前
- R5 提取公共函数是重构，需确保 HTTP 和 Pipe 两条路径行为完全一致
- R6 缓存增加内存占用（约几 MB），但大幅减少每次按键的 detokenize 调用
- R7 和 R8 改动极小，风险低

## 已排除的方向

- Lock 类竞态条件：project.md 明确标记"不要动"
- pending commit 处理顺序：project.md 明确标记"不要动"
- 模糊音零声母失效：user_config.ts 已关闭模糊音，有意为之
