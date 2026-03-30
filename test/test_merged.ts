let config;
try { config = (await import("./user_config.ts")).default; }
catch { config = (await import("./config.ts")).default; }
const { single_ci, commit } = config.runner;

// 模拟快速输入多个词
console.log("=== 逐词 commit ===");
const t0 = Date.now();
await commit("你", true, true);
await commit("你在", true, false);
await commit("你在干", true, false);
await commit("你在干什么", true, false);
await commit("你知道吗", false, true);
await commit("我想吃", false, true);
console.log(`commit 耗时: ${Date.now()-t0}ms`);

const t1 = Date.now();
const r = await single_ci(config.key2ZiInd("fan"));
console.log(`candidates 耗时: ${Date.now()-t1}ms`);
console.log("fan 候选:");
for (const c of r.candidates.slice(0, 5)) {
    console.log(`  ${c.word} (${c.score.toFixed(4)})`);
}

Deno.exit(0);
