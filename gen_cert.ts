/**
 * 生成自签名 TLS 证书（用于 HTTPS 本地服务器）
 * 需要系统安装 openssl
 * 生成的文件：cert.pem（证书）和 key.pem（私钥）
 */
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const certPath = path.join(__dirname, "cert.pem");
const keyPath = path.join(__dirname, "key.pem");

// 检查是否已存在
try {
	Deno.statSync(certPath);
	Deno.statSync(keyPath);
	console.log("证书文件已存在，跳过生成。如需重新生成，请先删除 cert.pem 和 key.pem");
	Deno.exit(0);
} catch {
	// 不存在，继续生成
}

const cmd = new Deno.Command("openssl", {
	args: [
		"req", "-x509", "-newkey", "rsa:2048",
		"-keyout", keyPath,
		"-out", certPath,
		"-days", "365",
		"-nodes",
		"-subj", "/CN=localhost",
		"-addext", "subjectAltName=DNS:localhost,IP:127.0.0.1",
	],
	stdout: "inherit",
	stderr: "inherit",
});

const { code } = await cmd.output();
if (code !== 0) {
	console.error("生成证书失败，请确保系统安装了 openssl");
	Deno.exit(1);
}

console.log(`证书已生成：\n  ${certPath}\n  ${keyPath}`);
console.log("Rime lua 端的 curl 需要加 --cacert 参数指向 cert.pem，或用 -k 跳过验证");
