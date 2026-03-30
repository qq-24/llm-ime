# LIME — LLM 驱动的拼音输入法

用大语言模型的 next-token 概率做候选词排序，本地运行，不联网。

## 3 步快速开始（Windows）

### 1. 准备

- 安装 [Deno](https://deno.com/)（Windows 打开 PowerShell 运行：`irm https://deno.land/install.ps1 | iex`）
- 安装 [小狼毫 (Weasel)](https://rime.im/)
- 下载一个 GGUF 模型，放到和 lime 同级的目录：

```
你的文件夹/
├── Qwen3.5-2B-Base.Q4_K_M.gguf   ← 模型（自动检测）
├── setup.bat                       ← 双击部署
├── start.bat                       ← 双击启动
└── lime/                           ← 本项目
```

推荐模型：
- [Qwen3.5-2B-Base.Q4_K_M.gguf](https://modelscope.cn/models/unsloth/Qwen3.5-2B-Base-GGUF)（~1.5GB，速度快）
- Qwen3.5-4B Q4_K_M（~2.5GB，更准但更慢）

> 💡 选 **base** 模型，不要选 instruct。输入法是续写任务，base 更准。

### 2. 部署

双击 `setup.bat`（或进入 lime 目录运行 `setup.bat`）。

自动完成：安装依赖 → 生成密钥 → 构建前端 → 配置 Rime。

### 3. 启动

双击 `start.bat`。

看到 `自动检测到模型: xxx` 和 `加载完成` 后，切换到「大模型拼音」输入法即可。

LLM 候选词带 ⚡ 标记。

---

## GPU 支持

自动检测：CUDA > Vulkan > Metal > CPU。

- **NVIDIA GPU**：装 [CUDA Toolkit](https://developer.nvidia.com/cuda-toolkit) 即可
- **AMD/Intel GPU**：装 [Vulkan SDK](https://vulkan.lunarg.com/) 即可
- **无 GPU**：自动回退 CPU

## 高级配置

如需自定义（双拼、模糊音、指定模型等），复制 `config.ts` 为 `user_config.ts` 修改。`user_config.ts` 优先于 `config.ts` 加载。

## 特性

- 上下文感知候选排序（越打越准）
- 长句补全（最多 3 条，每条最多 16 token）
- 自动学习用户词
- 全拼 / 双拼 / 模糊音
- Named Pipe 通信（不受代理/VPN 影响）

## 项目结构

```
lime/
├── main.ts          # 核心引擎
├── server.ts        # HTTP + Named Pipe 服务器
├── config.ts        # 默认配置（自动检测模型）
├── start.bat        # 启动脚本
├── setup.bat        # 一键部署
├── rime/            # Rime 集成
├── key_map/         # 拼音映射
├── userword/        # 用户词库
├── interface/       # Web 前端
├── assets/          # 拼音字典
├── test/            # 测试脚本
└── utils/           # 工具函数
```

## API

`http://127.0.0.1:5000`，Bearer Token 认证。Named Pipe `\\.\pipe\lime_ime` 无需认证。

- `POST /api/candidates` — `{ "keys": "nihao" }` → 候选词
- `POST /api/commit` — `{ "text": "你好" }` → 提交选词

## 开发

编译 http.dll：`x86_64-w64-mingw32-gcc -shared -O2 -o rime/lua/http.dll rime/lua/http.c -lole32 -loleaut32 -luuid`

构建前端：`cd interface && deno install && deno run build`

## 已知限制

- 准确率不如商业输入法（搜狗/微信用专门模型 + 几十亿词频数据）
- 通信明文，不要暴露公网

## 许可证

MIT
