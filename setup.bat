@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion

echo ========================================
echo   LIME 输入法 - 一键部署
echo ========================================
echo.

cd /d "%~dp0"

:: 检查 Deno
deno --version >nul 2>&1
if errorlevel 1 (
    echo [错误] 未检测到 Deno，请先安装：https://deno.com/
    pause
    exit /b 1
)

:: 安装依赖
echo [1/6] 检查依赖...
if not exist "node_modules" (
    echo 正在安装依赖...
    deno install --allow-scripts
)

:: 生成密钥
echo [2/6] 配置密钥...
set "KEY="
if not exist "key.txt" (
    echo 生成新密钥...
    for /f "tokens=3" %%a in ('deno run -A key.ts 2^>^&1 ^| findstr "Generated key:"') do set "KEY=%%a"
    if "!KEY!"=="" (
        echo [错误] 密钥生成失败，请检查依赖是否安装完整。
        pause
        exit /b 1
    )
    echo 密钥: !KEY!
) else (
    echo key.txt 已存在。
    set /p "KEY=请输入你的密钥（之前生成的，或直接回车跳过 Rime 配置）: "
)

:: 构建前端
echo [3/6] 构建前端...
if not exist "interface\dist" (
    deno run install_interface
    deno run build_interface
) else (
    echo 前端已构建，跳过。
)

:: 配置 Rime
echo [4/6] 配置 Rime...
set "RIME_DIR=%APPDATA%\Rime"

if not exist "%RIME_DIR%" (
    echo [提示] 未检测到 Rime 配置目录 %RIME_DIR%
    echo 请先安装小狼毫：https://rime.im/download/
    echo Rime 配置将跳过，其他功能正常。
    goto :skip_rime
)

if "!KEY!"=="" (
    echo 未提供密钥，跳过 Rime 配置。
    goto :skip_rime
)

:: 创建 lua 目录
if not exist "%RIME_DIR%\lua" mkdir "%RIME_DIR%\lua"

:: 复制文件
copy /y "rime\llm.schema.yaml" "%RIME_DIR%\" >nul
copy /y "rime\lua\fetch_text.lua" "%RIME_DIR%\lua\" >nul
copy /y "rime\lua\json.lua" "%RIME_DIR%\lua\" >nul
copy /y "rime\lua\llm_pinyin.lua" "%RIME_DIR%\lua\" >nul

:: 替换密钥
powershell -Command "(Get-Content '%RIME_DIR%\lua\llm_pinyin.lua' -Encoding UTF8) -replace [regex]::Escape('你的密钥'), '!KEY!' | Set-Content '%RIME_DIR%\lua\llm_pinyin.lua' -Encoding UTF8"

:: 配置 default.custom.yaml — 安全追加，不破坏已有配置
findstr /c:"schema: llm" "%RIME_DIR%\default.custom.yaml" >nul 2>&1
if errorlevel 1 (
    if not exist "%RIME_DIR%\default.custom.yaml" (
        (
            echo patch:
            echo     schema_list/+:
            echo         - schema: llm
        ) > "%RIME_DIR%\default.custom.yaml"
    ) else (
        findstr /c:"schema_list" "%RIME_DIR%\default.custom.yaml" >nul 2>&1
        if errorlevel 1 (
            (
                echo.
                echo     schema_list/+:
                echo         - schema: llm
            ) >> "%RIME_DIR%\default.custom.yaml"
        ) else (
            (
                echo         - schema: llm
            ) >> "%RIME_DIR%\default.custom.yaml"
        )
    )
)

echo Rime 配置完成！请右键托盘 Rime 图标 → 重新部署。

:skip_rime

:: 开机自启
echo.
echo [5/6] 开机自启动...
set /p "AUTOSTART=是否设置开机自启动？(y/n): "
if /i "!AUTOSTART!"=="y" (
    set "STARTUP=%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup"
    powershell -Command "$ws = New-Object -ComObject WScript.Shell; $sc = $ws.CreateShortcut('!STARTUP!\LIME Server.lnk'); $sc.TargetPath = '%~dp0start.bat'; $sc.WorkingDirectory = '%~dp0'; $sc.WindowStyle = 7; $sc.Save()"
    echo 已添加开机自启动。
)

echo.
echo [6/6] 部署完成！
echo.
echo 使用方法：
echo   1. 双击 start.bat 启动服务器
echo   2. 切换到"大模型拼音"输入法即可使用
echo.
pause
