# lime-usability — 技术设计

## 架构概览

5 个独立改动，无循环依赖：
- R1（词库持久化）改 server.ts + main.ts
- R2（请求取消）改 server.ts + main.ts
- R3（模型切换）改 user_config.ts
- R4（部署脚本）新建 setup.bat
- R5（启动脚本）新建 start.bat

## 详细设计

### R1: 词库持久化

**文件：server.ts（修改）**
- 在 /commit 路由中，commit 返回 newT 后，对 newT 调用 checkAddUserWord
- 如果通过检查，调用 addUserWord 加入内存，同时追加写入 config.userWordsPath
- 需要维护一个内存 Set 记录已有词，避免重复写入
- 启动时加载 preload_word.txt 的同时填充这个 Set

**实现思路：**
- 在 server.ts 中 config 加载后、用户词加载循环中，同时把词加入一个 `userWordsSet: Set<string>`
- /commit 路由中 commit 返回 newT 后：
  1. 检查 newT 是否已在 userWordsSet 中
  2. 调用 checkAddUserWord(newT) 验证
  3. 通过则 addUserWord(newT) + userWordsSet.add(newT) + Deno.writeTextFileSync(config.userWordsPath, newT + "\n", { append: true })

**写入格式：** 每行一个词，追加写入，与现有 preload_word.txt 格式一致。

### R2: 请求取消机制

**核心思路：** 服务端维护一个递增的请求 ID，single_ci 在关键检查点判断自己是否仍是最新请求，不是则提前返回空结果。

**文件：server.ts（修改）**
- 新增模块级变量 `let latestRequestId = 0`
- /candidates 路由开头：`const requestId = ++latestRequestId`
- 调用 single_ci 时传入一个 `isCancelled` 回调：`() => requestId !== latestRequestId`
- 如果 single_ci 返回前发现已取消，直接返回空 candidates

**文件：main.ts（修改）**
- single_ci 函数签名增加可选参数 `isCancelled?: () => boolean`
- 在以下检查点插入取消判断（如果 isCancelled 返回 true，立即返回 `{ candidates: [] }`）：
  1. 函数开头 modelEvalLock.acquire() 之后
  2. 长句补全循环的每次迭代开头（for 循环内）
  3. filterByPinyin 之后、长句补全之前
- 取消时不需要清理 sequence 状态，因为下一个请求会重新操作 sequence

**为什么不改 lua 端：** lua 端是 Rime 框架调用的，每次按键必须返回候选，无法跳过。改服务端取消旧请求是最有效的方式。

### R3: 模型切换

**文件：user_config.ts（修改）**
- modelPath 改为 `path.join(__dirname, "../Qwen3.5-2B-UD-Q4_K_XL.gguf")`
- 模糊音已关闭（上一轮已改）

### R4: 一键部署脚本

**文件：setup.bat（新建）**

脚本逻辑：
1. 检查 Deno 是否安装，未安装则提示
2. 检查 key.txt 是否存在，不存在则运行 `deno run -A key.ts` 生成密钥
3. 读取 key.txt 对应的明文密钥（需要从 key.ts 的输出中获取）
   - 改进：setup.bat 调用 `deno run -A key.ts`，key.ts 输出 "Generated key: xxx"，bat 解析这个输出
   - 如果 key.txt 已存在，提示用户输入已有密钥或生成新的
4. 检查 Rime 配置目录 `%APPDATA%\Rime` 是否存在
   - 不存在则提示安装小狼毫
5. 复制文件：
   - `rime\llm.schema.yaml` → `%APPDATA%\Rime\llm.schema.yaml`
   - `rime\lua\llm_pinyin.lua` → `%APPDATA%\Rime\lua\llm_pinyin.lua`（复制前替换密钥占位符）
   - `rime\lua\fetch_text.lua` → `%APPDATA%\Rime\lua\fetch_text.lua`
   - `rime\lua\json.lua` → `%APPDATA%\Rime\lua\json.lua`
6. 创建 `%APPDATA%\Rime\default.custom.yaml`（如果不存在或不包含 llm schema）
7. 调用 Rime 重新部署：`"%ProgramFiles(x86)%\Rime\weasel-*\WeaselDeployer.exe" /deploy`
   - 或提示用户手动重新部署

**密钥替换方式：** 用 PowerShell 的字符串替换，将 llm_pinyin.lua 中 `local key = "你的密钥"` 替换为实际密钥值。

### R5: 一键启动 + 开机自启

**文件：start.bat（新建）**

```
@echo off
cd /d "%~dp0"
start /min "LIME Server" deno run -A server.ts
```

`%~dp0` 确保从任何位置双击都能正确定位项目目录。`start /min` 最小化窗口。

**开机自启（在 setup.bat 中实现）：**
- 询问用户是否开机自启
- 如果是，创建 start.bat 的快捷方式到 `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup`
- 用 PowerShell 创建快捷方式（bat 本身不支持创建 .lnk）

## 影响评估

- R1 改动局限在 server.ts 的 /commit 路由，不影响其他功能
- R2 改动 single_ci 签名（新增可选参数），向后兼容，不影响 test 文件中的调用
- R3 只改 user_config.ts（.gitignore 中已排除）
- R4/R5 是新文件，不影响现有代码
