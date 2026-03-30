' silent_curl.vbs — 隐藏窗口执行 curl，输出写入临时文件
' 用法: cscript //nologo silent_curl.vbs "curl命令参数" "输出文件路径"
Dim args, outFile, cmd
args = WScript.Arguments(0)
outFile = WScript.Arguments(1)
cmd = "cmd /c " & args & " > """ & outFile & """ 2>&1"
Dim shell
Set shell = CreateObject("WScript.Shell")
shell.Run cmd, 0, True
