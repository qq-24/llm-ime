@echo off
cd /d "%~dp0"
taskkill /F /IM deno.exe >nul 2>&1
timeout /t 2 /nobreak >nul
:loop
echo [%date% %time%] Starting LIME server...
deno run -A server.ts
echo.
echo [%date% %time%] Server exited. Restarting in 5s... Press Ctrl+C to stop.
timeout /t 5 /nobreak >nul
goto loop
