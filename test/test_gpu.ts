import { getLlama } from "node-llama-cpp";
import * as path from "node:path";

const llama = await getLlama({ gpu: "vulkan" });
console.log("GPU:", llama.gpu);
console.log("Devices:", await llama.getGpuDeviceNames());

const modelPath = path.join(import.meta.dirname!, "../Qwen3.5-0.8B-UD-Q4_K_XL.gguf");
console.log("Loading:", modelPath);

const model = await llama.loadModel({ modelPath });
const ctx = await model.createContext({ contextSize: { max: 4096 } });
const seq = ctx.getSequence();

console.log("Context size:", ctx.contextSize);

// 测试推理速度
const tokens = model.tokenize("你好世界");
const start = Date.now();
await seq.evaluate(tokens);
console.log("Eval time:", Date.now() - start, "ms");

process.exit(0);
