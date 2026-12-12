# Follow the mod log.  Waits for the file if the game has not started yet.
$path = Join-Path $env:LOCALAPPDATA 'wdlegion-hook.log'
Write-Host "Log: $path"
Write-Host "Esperando al juego... (Ctrl+C para salir)"
$pos = 0
while ($true) {
    if (Test-Path $path) {
        $len = (Get-Item $path).Length
        if ($len -lt $pos) {
            $pos = 0
            Write-Host "--- el juego reinicio el log ---"
        }
        if ($len -gt $pos) {
            $fs = [System.IO.File]::Open($path, 'Open', 'Read', 'ReadWrite')
            $fs.Position = $pos
            $sr = New-Object System.IO.StreamReader($fs)
            $txt = $sr.ReadToEnd()
            $sr.Close()
            $fs.Close()
            if ($txt.Length -gt 0) {
                Write-Host -NoNewline $txt
            }
            $pos = $len
        }
    } else {
        $pos = 0
    }
    Start-Sleep -Milliseconds 300
}
