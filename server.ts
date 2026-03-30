import { Hono } from "hono";
import { bearerAuth } from "hono/bearer-auth";
import { cors } from "hono/cors";
import { serveStatic } from "hono/deno";
import { HTTPException } from "hono/http-exception";
import { logger } from "hono/logger";
import { verifyKey } from "./key.ts";
import type { Config } from "./utils/config.d.ts";

let userConfig: Config | undefined;

try {
	userConfig = (await import("./user_config.ts")).default;
} catch {
	console.log("使用默认配置");
}

const config = userConfig || (await import("./config.ts")).default;

const { single_ci, commit, getUserData, addUserWord, checkAddUserWord } =
	config.runner;

function arrayLimtPush<T>(arr: T[], item: T, maxLen: number) {
	arr.push(item);
	if (arr.length <= maxLen) return;
	for (let i = 0; i < arr.length - maxLen; i++) {
		arr.shift();
	}
}

const inputLogMaxLen = 10 ** 5;
export const inputLog: {
	keyDeltaTimes: Array<number>;
	lastKeyTime: number | null;
	ziDeltaTimes: Array<number>;
	lastZiTime: number | null;
	ziCount: number;
	lastCandidates: {
		time: number;
		candidates: string[];
	};
	offsetTimes: Record<number, Array<number>>;
} = {
	keyDeltaTimes: [],
	lastKeyTime: null,
	ziDeltaTimes: [],
	lastZiTime: null,
	ziCount: 0,
	lastCandidates: {
		time: 0,
		candidates: [],
	},
	offsetTimes: {},
};

const userWordsSet = new Set<string>();
try {
	const words = Deno.readTextFileSync(config.userWordsPath)
		.split("\n")
		.filter((w) => w.trim());
	const textEncoder = new TextEncoder();
	for (const [i, w] of words.entries()) {
		addUserWord(w);
		userWordsSet.add(w);		Deno.stdout.writeSync(
			textEncoder.encode(
				`加载用户词 ${(((i + 1) / words.length) * 100).toFixed(2)}%\r`,
			),
		);
	}
	console.log(`\n加载用户词完成，数量 ${words.length}`);
} catch {
	//
}

let latestRequestId = 0;
const app = new Hono();
const api = new Hono();
api.use(
	"/*",
	bearerAuth({
		verifyToken: (t) => {
			return verifyKey(t);
		},
	}),
);

api.use("*", logger());

api.post("/candidates", async (c) => {
	const requestId = ++latestRequestId;
	const body = await c.req.json<{ keys?: string }>();
	const keys = body.keys || "";

	console.log(keys);
	const time = Date.now();
	if (inputLog.lastKeyTime === null || keys.length === 1) {
		inputLog.lastKeyTime = time;
		inputLog.lastZiTime = time;
	} else {
		arrayLimtPush(
			inputLog.keyDeltaTimes,
			time - inputLog.lastKeyTime,
			inputLogMaxLen,
		);
		inputLog.lastKeyTime = time;
	}

	const pinyinInput = config.key2ZiInd(keys);
	const result = await single_ci(pinyinInput, () => requestId !== latestRequestId);

	if (result.candidates.length <= 1) {
		inputLog.lastZiTime = null;
	} else
		inputLog.lastCandidates = {
			time,
			candidates: result.candidates.map((c) => c.word),
		};

	// 限制返回候选词数量，避免 Rime lua 端解析巨大 JSON 卡死
	const maxCandidates = 9;
	const trimmed = {
		...result,
		candidates: result.candidates.slice(0, maxCandidates),
	};
	return c.json(trimmed);
});

api.post("/commit", async (c) => {
	try {
		const body = await c.req.json();
		const text = body.text || "";
		const isNew = body.new ?? true;
		const shouldUpdate = body.update ?? false;

		if (!text) {
			throw new HTTPException(400, { message: "未提供文本内容" });
		}
		// 立即返回，后台处理 commit（避免阻塞 Rime 的下一次请求）
		const commitAsync = async () => {
			try {
				const newT = await commit(text, shouldUpdate, isNew);
				if (newT && newT.length > 1 && !userWordsSet.has(newT)) {
					userWordsSet.add(newT);
					const canAdd = await checkAddUserWord(newT);
					if (canAdd) {
						try {
							Deno.writeTextFileSync(config.userWordsPath, newT + "\n", { append: true });
							addUserWord(newT);
						} catch (e) {
							userWordsSet.delete(newT);
							console.error("save word error:", e);
						}
					} else {
						userWordsSet.delete(newT);
					}
				}
			} catch (e) {
				console.error("commit error:", e);
			}
		};
		commitAsync();
		return c.json({ message: "文本提交成功" });
	} catch (e) {
		if (e instanceof HTTPException) throw e;
		console.error("commit route error:", e);
		throw new HTTPException(400, { message: "bad request" });
	}
});
api.get("/userdata", (c) => {
	return c.json(getUserData());
});

api.get("/inputlog", (c) => {
	return c.json(inputLog);
});

api.post("/learntext", async (c) => {
	const body = await c.req.text();
	await commit(body, true, true);
	return c.json({
		message: "文本提交成功",
	});
});

try {
	Deno.statSync("./interface/dist");
} catch {
	console.log(
		"没有构建前端，一些服务器页面可能不显示（不影响输入法），如果需要，运行：\ndeno run install_interface\ndeno run build_interface\n然后重启服务器",
	);
}

app.use(
	"*",
	cors({
		origin: "*",
	}),
);

app.use("/*", serveStatic({ root: "./interface/dist" }));

app.route("/api", api);

app.post("/candidates", (c) => {
	return api.fetch(c.req.raw);
});

app.post("/commit", (c) => {
	return api.fetch(c.req.raw);
});

export default app;

// 直接运行时自动启动 HTTPS（如果有证书）或 HTTP 服务器
if (import.meta.main) {
	const port = Number(Deno.env.get("PORT") || "5000");
	let useTls = false;
	let cert: string | undefined;
	let key: string | undefined;

	try {
		const __dirname = new URL(".", import.meta.url).pathname.replace(/^\/([A-Za-z]:)/, "$1");
		const certPath = __dirname + "cert.pem";
		const keyPath = __dirname + "key.pem";
		cert = Deno.readTextFileSync(certPath);
		key = Deno.readTextFileSync(keyPath);
		useTls = true;
	} catch {
		// 没有证书文件，使用 HTTP
	}

	if (useTls && cert && key) {
		Deno.serve({ port, cert, key }, app.fetch);
		console.log(`HTTPS 服务器已启动: https://127.0.0.1:${port}`);
	} else {
		Deno.serve({ port }, app.fetch);
		console.log(`HTTP 服务器已启动: http://127.0.0.1:${port}`);
		console.log("提示：运行 deno run -A gen_cert.ts 生成证书后可启用 HTTPS");
	}

	// Named Pipe 服务器（不走网络栈，不受代理/VPN/TUN 影响）
	import("node:net").then(({ createServer }) => {
		const PIPE_NAME = "\\\\.\\pipe\\lime_ime";
		const pipeServer = createServer((conn) => {
			conn.on("error", () => {});
			let buf = "";
			conn.on("data", (chunk: Uint8Array) => {
				buf += new TextDecoder().decode(new Uint8Array(chunk));
				// \0 is end-of-request marker
				const zeroIdx = buf.indexOf("\0");
				if (zeroIdx === -1) return;
				const raw = buf.slice(0, zeroIdx);
				buf = "";
				(async () => {
				try {
					const nlIdx = raw.indexOf("\n");
					if (nlIdx === -1) { conn.destroy(); return; }
					const header = raw.slice(0, nlIdx);
					const body = raw.slice(nlIdx + 1);
					const [method, reqPath] = header.split(" ", 2);

					if (reqPath === "/candidates" && method === "POST") {
						const requestId = ++latestRequestId;
						const { keys = "" } = JSON.parse(body);
						// debounce: 等 150ms，如果有新请求就跳过
						await new Promise(r => setTimeout(r, 150));
						if (requestId !== latestRequestId) {
							conn.end('200\n{"candidates":[]}');
							return;
						}
						console.log(keys);
						const pinyinInput = config.key2ZiInd(keys);
						const result = await single_ci(pinyinInput, () => requestId !== latestRequestId);
						const maxCandidates = 9;
						const trimmed = { ...result, candidates: result.candidates.slice(0, maxCandidates) };
						conn.end(`200\n${JSON.stringify(trimmed)}`);
					} else if (reqPath === "/commit" && method === "POST") {
						const { text = "", new: isNew = true, update = false } = JSON.parse(body);
						if (text) {
							commit(text, update, isNew).catch(e => console.error("pipe commit:", e));
						}
						conn.end(`200\n{"message":"ok"}`);
					} else {
						conn.end(`404\n{"error":"not found"}`);
					}
				} catch (e) {
					try { conn.end(`500\n${String(e)}`); } catch {}
				}
				})();
			});
		});
		pipeServer.listen(PIPE_NAME, () => {
			console.log(`Named Pipe 已启动: ${PIPE_NAME}`);
		});
		pipeServer.on("error", (e: Error) => {
			console.error("Pipe error:", e.message);
		});
	});
}
