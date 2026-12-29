$ErrorActionPreference = 'Stop'
$executable = Join-Path $env:UE_ROOT 'Engine/Binaries/Win64/UnrealBuildAccelerator/x64/UbaCacheService.exe'

$logs = Join-Path $env:ProgramData 'Epic/UbaCacheService/Logs'
[void][IO.Directory]::CreateDirectory($logs)
$logPrefix = Join-Path $logs "service-$(Get-Date -Format yyyyMMdd-HHmmss)-$PID"

Start-Process -FilePath $executable -ArgumentList '-port=127.0.0.1:1347' -WindowStyle Hidden `
    -RedirectStandardOutput "$logPrefix.log" -RedirectStandardError "$logPrefix.err"
