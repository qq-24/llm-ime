let config;
try {
    config = (await import("./user_config.ts")).default;
} catch {
    config = (await import("./config.ts")).default;
}

const { single_ci, commit } = config.runner;

console.log("Ready");

// Test "nijiaosmmz"
console.log("\nInput: nijiaosmmz");
const result = await single_ci(config.key2ZiInd("nijiaosmmz"));
console.log("Candidates:");
for (const c of result.candidates.slice(0, 10)) {
    console.log(`  ${c.word} (score=${c.score.toFixed(4)}, keys=${c.consumedkeys})`);
}

// Test after commit
console.log("\n--- After commit '你好' ---");
await commit("你好", false, true);

const r2 = await single_ci(config.key2ZiInd("w"));
console.log("Input: w (after commit)");
for (const c of r2.candidates.slice(0, 5)) {
    console.log(`  ${c.word} (score=${c.score.toFixed(4)})`);
}

console.log("\n--- After commit '我想' ---");
await commit("我想", false, true);

const r3 = await single_ci(config.key2ZiInd("z"));
console.log("Input: z (after '我想')");
for (const c of r3.candidates.slice(0, 5)) {
    console.log(`  ${c.word} (score=${c.score.toFixed(4)})`);
}

Deno.exit(0);
