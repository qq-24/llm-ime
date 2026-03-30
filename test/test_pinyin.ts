const configMod = await import("./user_config.ts").catch(() => import("./config.ts"));
const config = configMod.default;

const result = config.key2ZiInd("ceyixia");
console.log("ceyixia:");
for (const group of result) {
    console.log("  ", group.map(x => x.ind + "(" + x.key + ")").join(" | "));
}

const result2 = config.key2ZiInd("ce");
console.log("\nce:");
for (const group of result2) {
    console.log("  ", group.map(x => x.ind + "(" + x.key + ")").join(" | "));
}

Deno.exit(0);
