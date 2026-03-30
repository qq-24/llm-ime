import path from "node:path";
import { fileURLToPath } from "node:url";
import { load_pinyin } from "./key_map/pinyin/gen_zi_pinyin.ts";
import { keys_to_pinyin } from "./key_map/pinyin/keys_to_pinyin.ts";
import { initLIME } from "./main.ts";
import type { Config } from "./utils/config.d.ts";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const parentDir = path.join(__dirname, "..");

// 自动检测上级目录的 gguf 模型文件，优先选 base 模型
function findModel(): string | undefined {
	try {
		const files = [...Deno.readDirSync(parentDir)]
			.filter((f) => f.isFile && f.name.endsWith(".gguf"))
			.map((f) => f.name);
		if (files.length === 0) return undefined;
		// 优先 Base，其次按文件名排序取第一个
		const base = files.find((f) => /base/i.test(f));
		const picked = base ?? files.sort()[0];
		console.log(`自动检测到模型: ${picked}`);
		return path.join(parentDir, picked);
	} catch {
		return undefined;
	}
}

const modelPath = findModel();
if (!modelPath) {
	console.error("错误：未找到模型文件。请将 .gguf 模型放到 lime 的上级目录。");
	Deno.exit(1);
}

const config: Config = {
	runner: await initLIME({
		ziInd: load_pinyin(),
		omitContext: true,
		modelPath,
	}),
	key2ZiInd: (key: string) =>
		keys_to_pinyin(key, {
			shuangpin: false,
			fuzzy: { initial: {}, final: {} },
		}),
	userWordsPath: path.join(__dirname, "userword/preload_word.txt"),
};

export default config;
