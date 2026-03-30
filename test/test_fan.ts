let config;
try { config = (await import("./user_config.ts")).default; }
catch { config = (await import("./config.ts")).default; }
const { single_ci, commit } = config.runner;

await commit("我想吃", false, true);
const r = await single_ci(config.key2ZiInd("fan"));
console.log("'我想吃' + fan:");
for (const c of r.candidates.slice(0, 9)) {
    console.log(`  ${c.word} (${c.score.toFixed(4)})`);
}
Deno.exit(0);
