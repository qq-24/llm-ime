# LIME — LLM 驱动的拼音输入法

用大语言模型的 next-token 概率分布做候选词排序，替代传统 n-gram/HMM 方案。基于 Rime 输入法框架，本地运行，不联网。

## 特性

- LLM 驱动的候选词排序（上下文感知，越打越准）
- 长句补全（最多 16 个 token 连续预测）
- 自动学习用户词（打过的词下次自动出现）
- GPU 自动适配（CUDA / Vulkan / Metal / CPU 自动检测）
- 全拼 + 双拼 + 模糊音支持
- Named Pipe 通信（不受代理/VPN/TUN 影响）
- Web 前端（调试、统计、演示）

## 系统要求

- Windows 10/11（Rime 输入法集成依赖 Windows）
- [Deno](https://deno.com/) 2.x
- [小狼毫 (Weasel)](https://rime.im/) 0.15+
- GPU（推荐）：NVIDIA GPU（CUDA）或 AMD/Intel GPU（Vulkan）。无 GPU 时自动回退 CPU

## 快速开始

### 1. 克隆项目

```bash
git clone https://github.com/xushengfeng/lime
cd lime
```

### 2. 下载模型

下载一个 GGUF 格式的 Qwen 模型放到项目上级目录。推荐：

- **2B（推荐，平衡速度和质量）**：[Qwen3.5-2B-Base.Q4_K_M.gguf](https://modelscope.cn/models/unsloth/Qwen3.5-2B-Base-GGUF)
- **4B（更准但更慢）**：Qwen3.5-4B 的 Q4_K_M 量化
- **0.6B（最快但较蠢）**：Qwen3-0.6B-IQ4_XS.gguf

> 💡 **选 base 模型，不要选 instruct 模型。** 输入法本质是续写任务，base 模型的 next-token 预测比 instruct 模型更准。

放置位置示例：
```
父目录/
├── Qwen3.5-2B-Base.Q4_K_M.gguf   ← 模型文件
└── lime/                           ← 本项目
```

### 3. 一键部署

```bash
# Windows 下双击 setup.bat，或在命令行运行：
setup.bat
```

setup.bat 会自动完成：
- 安装 Deno 依赖
- 生成 API 密钥
- 构建 Web 前端
- 复制 Rime 配置文件到小狼毫目录
- 注入密钥到 Rime lua 脚本
- 可选设置开机自启

### 4. 配置模型

复制 `config.ts` 为 `user_config.ts`，修改模型路径：

```typescript
modelPath: path.join(__dirname, "../Qwen3.5-2B-Base.Q4_K_M.gguf"),
```

其他可配置项：
- `shuangpin`：是否启用双拼（默认 false）
- `fuzzy`：模糊音配置（默认关闭）

### 5. 启动服务

```bash
# 双击 start.bat，或：
deno run -A server.ts
```

看到 `加载完成` 和 `Named Pipe 已启动` 后，切换到「大模型拼音」输入法即可使用。

> ⚡ LLM 候选词带闪电标记，与词典兜底候选区分。

## GPU 支持

项目自动检测可用 GPU 后端，优先级：CUDA > Vulkan > Metal > CPU。

- **NVIDIA GPU**：安装 [CUDA Toolkit](https://developer.nvidia.com/cuda-toolkit)，node-llama-cpp 会自动使用 CUDA
- **AMD/Intel GPU**：安装 [Vulkan SDK](https://vulkan.lunarg.com/)，自动使用 Vulkan
- **macOS**：自动使用 Metal
- **无 GPU**：自动回退 CPU（速度较慢）

如需强制指定 GPU 后端，修改 `main.ts` 中 `getLlama({ gpu: "auto" })` 为 `"cuda"` / `"vulkan"` / `false`。

## 项目结构

```
lime/
├── main.ts          # 核心引擎（模型加载、候选词生成、长句补全）
├── server.ts        # HTTP + Named Pipe 服务器
├── config.ts        # 默认配置
├── user_config.ts   # 用户自定义配置（.gitignore）
├── key.ts           # 密钥生成和验证
├── start.bat        # 启动脚本（自动重启）
├── setup.bat        # 一键部署脚本
├── rime/            # Rime 输入法集成
│   ├── llm.schema.yaml      # Rime 方案配置
│   └── lua/
│       ├── llm_pinyin.lua    # Rime lua 翻译器
│       ├── fetch_text.lua    # HTTP 请求封装
│       ├── http.c            # Named Pipe 客户端 + UI Automation（C 源码）
│       └── http.dll          # 编译产物
├── key_map/         # 拼音映射（全拼、双拼、模糊音）
├── userword/        # 用户词库
├── interface/       # Web 前端（Vite + TypeScript）
└── assets/          # 拼音字典
```

## 工作原理

1. 用户在 Rime 中输入拼音
2. Rime lua 脚本通过 Named Pipe 发送按键到后端
3. 后端将按键解析为拼音序列
4. 用拼音过滤 LLM 的 next-token 概率分布，生成候选词
5. 按拼音长度分组，组内按概率排序返回
6. 用户选词后，commit 更新 LLM 上下文，新词自动学习

长句补全：首选候选确定后，继续用 LLM 预测后续 token（最多 16 步），拼接成长句候选。

## API

服务器默认监听 `http://127.0.0.1:5000`，需要 Bearer Token 认证。

- `POST /api/candidates` — 获取候选词。Body: `{ "keys": "nihao" }`
- `POST /api/commit` — 提交选词。Body: `{ "text": "你好", "new": true }`
- `GET /api/userdata` — 获取用户数据
- `GET /api/inputlog` — 获取输入统计
- `POST /api/learntext` — 学习文本

Named Pipe 路径 `\\.\pipe\lime_ime` 支持相同的 `/candidates` 和 `/commit` 接口，无需认证。

## 开发

### 编译 http.dll

修改 `rime/lua/http.c` 后需要重新编译：

```bash
cd rime/lua
x86_64-w64-mingw32-gcc -shared -O2 -o http.dll http.c -lole32 -loleaut32 -luuid
```

编译后将 http.dll 复制到 Rime 配置目录的 `lua/` 下，重启小狼毫。

### 构建前端

```bash
cd interface
deno install
deno run build
```

构建产物在 `interface/dist/`，通过 `http://127.0.0.1:5000/demo.html?passwd=你的密钥` 访问。

## 已知限制

- 通用 LLM 做输入法的准确率不如商业输入法（搜狗/微信等用专门的翻译模型 + 几十亿条词频数据）
- base 模型比 instruct 模型更适合输入法，但 2B base 仍然不够准
- 首字母缩写输入（如 gj→感觉）依赖上下文，准确率有限
- 通信过程为明文，不要把服务器暴露在公网或局域网

## 许可证

MIT
