@echo off
cd /d "%~dp0"
:loop
echo [%date% %time%] 启动 LIME 服务器...
deno run -A server.ts
echo.
echo [%date% %time%] 服务器已退出，5秒后自动重启...
echo 按 Ctrl+C 停止
timeout /t 5 /nobreak >nul
goto loop
