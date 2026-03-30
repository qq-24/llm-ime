@echo off
cd /d "%~dp0"
start /min "LIME Server" deno run -A server.ts
