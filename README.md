# LIME — LLM 驱动的拼音输入法

用大语言模型的 next-token 概率做候选词排序，本地运行，不联网。

## 3 步快速开始（Windows）

### 1. 准备环境

- 安装 [Deno](https://deno.com/)
- 安装 [小狼毫 (Weasel)](https://rime.im/)
- 下载模型（二选一）：
  - **推荐**：[Qwen3.5-2B-Base.Q4_K_M.gguf](https://modelscope.cn/models/unsloth/Qwen3.5-2B-Base-GGUF)（~1.5GB，速度快）
  - **更准**：Qwen3.5-4B 的 Q4_K_M 量化（~2.5GB，更慢）

> 💡 选 **base** 模型，不要选 instruct。输入法是续写任务，base 更准。

### 2. 部署

```bash
git clone https://github.com/xushengfeng/lime
cd lime
```

把模型文件放到 lime 的**上级目录**：

```
父目录/
├── Qwen3.5-2B-Base.Q4_K_M.gguf   ← 模型
└── lime/                           ← 本项目
```

运行一键部署：

```bash
setup.bat
```

然后复制 `config.ts` 为 `user_config.ts`，修改模型路径：

```typescript
modelPath: path.join(__dirname, "../Qwen3.5-2B-Base.Q4_K_M.gguf"),
```

### 3. 使用

```bash
start.bat
```

看到 `加载完成` 后，切换到「大模型拼音」输入法即可。LLM 候选词带 ⚡ 标记。

---

## GPU 支持

自动检测：CUDA > Vulkan > Metal > CPU。

- **NVIDIA GPU**：装 [CUDA Toolkit](https://developer.nvidia.com/cuda-toolkit) 即可
- **AMD/Intel GPU**：装 [Vulkan SDK](https://vulkan.lunarg.com/) 即可
- **无 GPU**：自动回退 CPU

## 特性

- 上下文感知候选排序（越打越准）
- 长句补全（最多 3 条，每条最多 16 token）
- 自动学习用户词
- 全拼 / 双拼 / 模糊音
- Named Pipe 通信（不受代理/VPN 影响）
- Web 调试前端

## 配置

`user_config.ts` 中可配置：

- `modelPath`：模型文件路径
- `shuangpin`：双拼开关（默认关）
- `fuzzy`：模糊音（默认关）

## 项目结构

```
lime/
├── main.ts          # 核心引擎
├── server.ts        # HTTP + Named Pipe 服务器
├── config.ts        # 默认配置
├── start.bat        # 启动脚本
├── setup.bat        # 一键部署
├── rime/            # Rime 集成（schema + lua + dll）
├── key_map/         # 拼音映射
├── userword/        # 用户词库
├── interface/       # Web 前端
├── assets/          # 拼音字典
├── test/            # 测试脚本
└── utils/           # 工具函数
```

## API

`http://127.0.0.1:5000`，Bearer Token 认证。

- `POST /api/candidates` — `{ "keys": "nihao" }` → 候选词
- `POST /api/commit` — `{ "text": "你好" }` → 提交选词
- `GET /api/inputlog` — 输入统计

Named Pipe `\\.\pipe\lime_ime` 支持同样接口，无需认证。

## 开发

编译 http.dll（修改 `rime/lua/http.c` 后）：

```bash
x86_64-w64-mingw32-gcc -shared -O2 -o rime/lua/http.dll rime/lua/http.c -lole32 -loleaut32 -luuid
```

构建前端：

```bash
cd interface && deno install && deno run build
```

## 已知限制

- 准确率不如商业输入法（搜狗/微信用专门模型 + 几十亿词频数据）
- 2B 模型能力有限，4B+ 更准但更慢
- 通信明文，不要暴露公网

## 许可证

MIT
