# lime-usability — 任务列表

- [x] Task 1: 词库持久化
  - 目标：commit 新词时自动保存到 preload_word.txt，重启后恢复
  - 涉及文件：server.ts
  - 修改说明：
    1. 在 config 加载后、用户词加载循环中，创建 `userWordsSet: Set<string>`，加载时同步填充
    2. 在 /commit 路由中，commit 返回 newT 后：
       - 跳过空值、单字符
       - 检查 userWordsSet 是否已有
       - 调用 checkAddUserWord(newT) 验证
       - 通过则：addUserWord(newT) + userWordsSet.add(newT) + Deno.writeTextFileSync 追加写入
    3. 追加写入格式：`newT + "\n"`，使用 `{ append: true }`
  - 测试要点：commit 后文件新增一行；重复 commit 同一词不重复写入；重启后词仍可用

- [x] Task 2: 请求取消机制
  - 目标：快速输入时新请求取消旧请求，避免漏字母和延迟堆积
  - 涉及文件：server.ts, main.ts
  - 修改说明：
    1. server.ts：新增模块级 `let latestRequestId = 0`
    2. /candidates 路由开头：`const requestId = ++latestRequestId`
    3. 调用 single_ci 时传入 `() => requestId !== latestRequestId` 作为 isCancelled 回调
    4. main.ts：single_ci 签名增加可选参数 `isCancelled?: () => boolean`
    5. 在 modelEvalLock.acquire() 之后插入：`if (isCancelled?.()) return { candidates: [] }`
    6. 在长句补全 for 循环每次迭代开头插入同样的取消检查
    7. 在 filterByPinyin 之后、长句补全之前插入取消检查
  - 测试要点：快速连续发送多个 /candidates 请求，只有最后一个返回完整结果；旧请求返回空 candidates

- [x] Task 3: 模型切换到 Qwen3.5-2B
  - 目标：user_config.ts 使用 Qwen3.5-2B-UD-Q4_K_XL.gguf
  - 涉及文件：user_config.ts
  - 修改说明：
    1. modelPath 改为 `path.join(__dirname, "../Qwen3.5-2B-UD-Q4_K_XL.gguf")`
  - 测试要点：服务器启动日志显示加载正确的模型文件

- [x] Task 4: 一键部署脚本
  - 目标：setup.bat 自动配置 Rime + 生成密钥 + 可选开机自启
  - 涉及文件：setup.bat（新建）
  - 修改说明：
    1. 检查 Deno 是否可用（`deno --version`），不可用则提示安装并退出
    2. 检查 key.txt 是否存在：
       - 不存在：运行 `deno run -A key.ts`，用 `for /f` 解析输出中 "Generated key: " 后面的密钥
       - 已存在：提示用户输入已有密钥（或跳过 Rime 配置）
    3. 检查 `%APPDATA%\Rime` 目录：
       - 不存在：提示安装小狼毫后重新运行
    4. 创建 `%APPDATA%\Rime\lua\` 目录（如不存在）
    5. 复制 rime\llm.schema.yaml → %APPDATA%\Rime\
    6. 复制 rime\lua\fetch_text.lua → %APPDATA%\Rime\lua\
    7. 复制 rime\lua\json.lua → %APPDATA%\Rime\lua\
    8. 复制 rime\lua\llm_pinyin.lua → %APPDATA%\Rime\lua\，用 PowerShell 替换密钥占位符：
       `powershell -Command "(Get-Content '%APPDATA%\Rime\lua\llm_pinyin.lua') -replace '你的密钥', '%KEY%' | Set-Content '%APPDATA%\Rime\lua\llm_pinyin.lua'"`
    9. 检查 %APPDATA%\Rime\default.custom.yaml 是否包含 "schema: llm"：
       - 不包含：创建或追加 patch 内容
    10. 提示用户重新部署 Rime（右键托盘图标 → 重新部署）
    11. 询问是否开机自启：
        - 是：用 PowerShell 创建 start.bat 的快捷方式到启动文件夹
  - 测试要点：在干净环境运行后 Rime 配置目录包含所有文件；密钥已替换；default.custom.yaml 正确

- [x] Task 5: 一键启动脚本
  - 目标：双击启动服务器，窗口最小化
  - 涉及文件：start.bat（新建）
  - 修改说明：
    1. `@echo off`
    2. `cd /d "%~dp0"` 切换到脚本所在目录
    3. `start /min "LIME Server" deno run -A server.ts` 最小化启动
  - 测试要点：双击后服务器启动，窗口最小化到任务栏；curl 测试 /candidates 正常响应

- [x] Task 6: git 提交所有改动
  - 目标：每个功能独立提交
  - 涉及文件：所有修改的文件
  - 修改说明：
    1. Task 1 完成后提交：`git add server.ts && git commit -m "词库持久化：commit 时自动保存新词"`
    2. Task 2 完成后提交：`git add server.ts main.ts && git commit -m "请求取消机制：快速输入时取消旧请求"`
    3. Task 4 完成后提交：`git add setup.bat && git commit -m "添加一键部署脚本"`
    4. Task 5 完成后提交：`git add start.bat && git commit -m "添加一键启动脚本"`
  - 测试要点：git log 显示独立的提交记录

## 手动验证清单

- 启动服务器后在 demo 页面输入"你觉得呢"，确认候选正确
- 选词后检查 preload_word.txt 是否新增了词
- 重启服务器，确认之前的词仍在候选中
- 快速连续输入，确认不漏字母
- 运行 setup.bat，确认 Rime 配置完成
- 切换到"大模型拼音"输入法，确认能正常使用
- 双击 start.bat，确认服务器最小化启动
