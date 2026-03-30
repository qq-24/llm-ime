@echo off
cd /d "%~dp0"
:loop
echo [%date% %time%] Starting LIME server...
deno run -A server.ts
echo.
echo [%date% %time%] Server exited. Restarting in 5s... Press Ctrl+C to stop.
timeout /t 5 /nobreak >nul
goto loop
