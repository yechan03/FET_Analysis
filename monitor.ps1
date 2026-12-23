param([string]$Port = 'COM3', [int]$Seconds = 0)
$ErrorActionPreference = 'Stop'
$serial = [System.IO.Ports.SerialPort]::new($Port, 230400, 'None', 8, 'One')
$serial.DtrEnable = $true
try {
    $serial.Open()
    Write-Host "$Port 230400 8N1 | Ctrl+C to stop"
    $log = Join-Path $PSScriptRoot ("build\uart_{0}.log" -f (Get-Date -Format yyyyMMdd_HHmmss_fff))
    Write-Host "Saving UART to $log"
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($Seconds -eq 0 -or $timer.Elapsed.TotalSeconds -lt $Seconds) {
        $data = $serial.ReadExisting()
        if ($data) {
            [IO.File]::AppendAllText($log, $data)
            Write-Host -NoNewline $data
        }
        Start-Sleep -Milliseconds 50
    }
} finally {
    $serial.Dispose()
}
