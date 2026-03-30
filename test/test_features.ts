let config;
try { config = (await import("./user_config.ts")).default; }
catch { config = (await import("./config.ts")).default; }

const { single_ci, commit, getUserData, addUserWord, checkAddUserWord } = config.runner;

console.log("=== 1. 基本候选词 ===");
const r1 = await single_ci(config.key2ZiInd("nihao"));
console.log("nihao:", r1.candidates.slice(0, 5).map(c => c.word).join(", "));

console.log("\n=== 2. 长句补全 ===");
const r2 = await single_ci(config.key2ZiInd("nijiaosmmz"));
console.log("nijiaosmmz:", r2.candidates.slice(0, 3).map(c => `${c.word}(${c.consumedkeys}字母)`).join(", "));

console.log("\n=== 3. 上下文影响 ===");
const r3a = await single_ci(config.key2ZiInd("h"));
console.log("无上下文 h:", r3a.candidates.slice(0, 3).map(c => `${c.word}(${c.score.toFixed(3)})`).join(", "));

await commit("今天天气", false, true);
const r3b = await single_ci(config.key2ZiInd("h"));
console.log("commit '今天天气' 后 h:", r3b.candidates.slice(0, 3).map(c => `${c.word}(${c.score.toFixed(3)})`).join(", "));

await commit("我想吃", false, true);
const r3c = await single_ci(config.key2ZiInd("f"));
console.log("commit '我想吃' 后 f:", r3c.candidates.slice(0, 3).map(c => `${c.word}(${c.score.toFixed(3)})`).join(", "));

console.log("\n=== 4. 用户词库 ===");
const ud = getUserData();
console.log("用户词数量:", ud.userWords?.length ?? "N/A");
const canAdd = await checkAddUserWord("测试词");
console.log("checkAddUserWord('测试词'):", canAdd);

console.log("\n=== 5. 拼音解析 ===");
for (const input of ["ceyixia", "nihao", "shenmeyang", "w"]) {
    const parsed = config.key2ZiInd(input);
    console.log(`${input}: [${parsed.map(g => g[0].ind).join(", ")}]`);
}

console.log("\n=== 6. Vulkan GPU ===");
// 通过推理速度间接验证
const t0 = Date.now();
await single_ci(config.key2ZiInd("woaini"));
const t1 = Date.now();
await single_ci(config.key2ZiInd("jintianzenmeyangne"));
const t2 = Date.now();
console.log(`woaini: ${t1-t0}ms, jintianzenmeyangne: ${t2-t1}ms`);
console.log(t1-t0 < 500 && t2-t1 < 1000 ? "GPU 加速正常" : "可能未使用 GPU");

console.log("\n=== 全部验证完成 ===");
Deno.exit(0);
