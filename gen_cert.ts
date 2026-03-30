/**
 * 生成自签名 TLS 证书（用于 HTTPS 本地服务器）
 * 优先使用 openssl，Windows 上回退到 PowerShell
 * 生成的文件：cert.pem（证书）和 key.pem（私钥）
 */
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const certPath = path.join(__dirname, "cert.pem");
const keyPath = path.join(__dirname, "key.pem");

try {
	Deno.statSync(certPath);
	Deno.statSync(keyPath);
	console.log("证书文件已存在，跳过生成。如需重新生成，请先删除 cert.pem 和 key.pem");
	Deno.exit(0);
} catch {
	// 不存在，继续生成
}

async function tryOpenssl(): Promise<boolean> {
	try {
		const cmd = new Deno.Command("openssl", {
			args: [
				"req", "-x509", "-newkey", "rsa:2048",
				"-keyout", keyPath, "-out", certPath,
				"-days", "365", "-nodes",
				"-subj", "/CN=localhost",
				"-addext", "subjectAltName=DNS:localhost,IP:127.0.0.1",
			],
			stdout: "inherit",
			stderr: "inherit",
		});
		const { code } = await cmd.output();
		return code === 0;
	} catch {
		return false;
	}
}

async function tryPowershell(): Promise<boolean> {
	try {
		const certWin = certPath.replaceAll("/", "\\\\");
		const keyWin = keyPath.replaceAll("/", "\\\\");
		const lines = [
			"$ErrorActionPreference = 'Stop'",
			"$cert = New-SelfSignedCertificate -DnsName 'localhost','127.0.0.1' -CertStoreLocation 'Cert:\\CurrentUser\\My' -NotAfter (Get-Date).AddYears(1)",
			"$pem = '-----BEGIN CERTIFICATE-----' + \"`n\" + [Convert]::ToBase64String($cert.RawData, 'InsertLineBreaks') + \"`n\" + '-----END CERTIFICATE-----'",
			"Set-Content -Path '" + certWin + "' -Value $pem -Encoding ASCII",
			"$rsa = $cert.PrivateKey",
			"$kb = $rsa.ExportPkcs8PrivateKey()",
			"$kpem = '-----BEGIN PRIVATE KEY-----' + \"`n\" + [Convert]::ToBase64String($kb, 'InsertLineBreaks') + \"`n\" + '-----END PRIVATE KEY-----'",
			"Set-Content -Path '" + keyWin + "' -Value $kpem -Encoding ASCII",
			"Remove-Item ('Cert:\\CurrentUser\\My\\' + $cert.Thumbprint)",
			"Write-Host 'OK'",
		];
		const cmd = new Deno.Command("powershell.exe", {
			args: ["-NoProfile", "-Command", lines.join("; ")],
			stdout: "inherit",
			stderr: "inherit",
		});
		const { code } = await cmd.output();
		return code === 0;
	} catch {
		return false;
	}
}

if (await tryOpenssl()) {
	console.log("证书已生成（openssl）：\n  " + certPath + "\n  " + keyPath);
} else if (await tryPowershell()) {
	console.log("证书已生成（PowerShell）：\n  " + certPath + "\n  " + keyPath);
} else {
	console.error("生成证书失败。请安装 openssl 或使用 Windows PowerShell。");
	Deno.exit(1);
}
