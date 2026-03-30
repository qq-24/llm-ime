let config;
try { config = (await import("./user_config.ts")).default; }
catch { config = (await import("./config.ts")).default; }
const { single_ci } = config.runner;

const t0 = Date.now();
const r = await single_ci(config.key2ZiInd("nbn"));
console.log(`nbn: ${Date.now()-t0}ms`);
for (const c of r.candidates.slice(0, 5)) {
    console.log(`  ${c.word} (${c.score.toFixed(4)}, keys=${c.consumedkeys})`);
}

const t1 = Date.now();
const r2 = await single_ci(config.key2ZiInd("sbs"));
console.log(`\nsbs: ${Date.now()-t1}ms`);
for (const c of r2.candidates.slice(0, 5)) {
    console.log(`  ${c.word} (${c.score.toFixed(4)}, keys=${c.consumedkeys})`);
}

Deno.exit(0);
