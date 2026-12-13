param(
    [string]$Executable,
    [int]$CapacityGB,
    [string]$LogPrefix
)

$ErrorActionPreference = 'Stop'
Start-Process -FilePath $Executable -ArgumentList '-port=127.0.0.1:1347', "-capacity=$CapacityGB" `
    -WindowStyle Hidden -RedirectStandardOutput "$LogPrefix.log" -RedirectStandardError "$LogPrefix.err"
