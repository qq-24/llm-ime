$pipe = New-Object System.IO.Pipes.NamedPipeClientStream('.', 'lime_ime', [System.IO.Pipes.PipeDirection]::InOut)
$pipe.Connect(3000)
$data = "POST /candidates`n{`"keys`":`"nijiaosmmz`"}"
$bytes = [System.Text.Encoding]::UTF8.GetBytes($data)
$pipe.Write($bytes, 0, $bytes.Length)
$pipe.Flush()
Start-Sleep -Milliseconds 3000
$buf = New-Object byte[] 65536
$read = $pipe.Read($buf, 0, $buf.Length)
$resp = [System.Text.Encoding]::UTF8.GetString($buf, 0, $read)
$pipe.Dispose()
Write-Host $resp
