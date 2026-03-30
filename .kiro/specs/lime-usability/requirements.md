# lime-usability — 需求文档

## R1: 词库持久化
- 描述：用户在输入过程中 commit 的多 token 词自动保存到磁盘，服务器重启后自动恢复
- 验收标准：
  - [ ] commit 新词后，preload_word.txt 中出现该词
  - [ ] 重启服务器后，之前 commit 的词仍在候选列表中
  - [ ] 单 token 词和无拼音映射的词不写入
  - [ ] 不重复写入已存在的词

## R2: 请求取消机制（漏字母优化）
- 描述：快速连续输入时，新的 /candidates 请求应取消正在处理的旧请求，确保始终处理最新的完整按键序列
- 验收标准：
  - [ ] 快速输入时服务端只处理最新一次请求的按键
  - [ ] 不会因为旧请求占用 sequence 导致新请求等待过久
  - [ ] 长句补全操作也能被取消

## R3: 模型切换支持
- 描述：user_config.ts 配置指向 Qwen3.5-2B-UD-Q4_K_XL.gguf，支持用户方便切换模型
- 验收标准：
  - [ ] 默认使用 Qwen3.5-2B 模型
  - [ ] 修改 modelPath 即可切换到其他模型

## R4: 一键部署脚本
- 描述：setup.bat 自动完成 Rime 配置（复制 schema + lua 文件、写入密钥、创建 default.custom.yaml、触发重新部署）
- 验收标准：
  - [ ] 运行 setup.bat 后 Rime 配置目录包含所有必要文件
  - [ ] llm_pinyin.lua 中密钥已替换为实际值
  - [ ] default.custom.yaml 包含 llm schema
  - [ ] 如果 key.txt 不存在，自动生成密钥

## R5: 一键启动 + 开机自启
- 描述：start.bat 一键启动服务器（最小化窗口），可选注册开机自启动
- 验收标准：
  - [ ] 双击 start.bat 启动服务器，窗口最小化
  - [ ] setup.bat 中提供开机自启选项（快捷方式放入启动文件夹）

## 意图更新

以下内容需要 main agent 写入 .kiro/INTENT.md：
- 项目目标：将 LIME 从开发者工具改进为可日用的输入法
- 模型选择：默认使用 Qwen3.5-2B-UD-Q4_K_XL.gguf，用户可在 user_config.ts 中切换
- GPU 策略：默认 Vulkan 加速（AMD Radeon 780M）
- 通信安全：支持 HTTPS 自签名证书（已实现）
- 词库持久化：运行时新词自动追加到 preload_word.txt
- 部署方式：bat 脚本部署，不使用 deno compile（因 native addon 不兼容）
