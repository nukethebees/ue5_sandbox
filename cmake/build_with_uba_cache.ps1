param(
    [string]$EngineRoot,
    [int]$CapacityGB
)

$ErrorActionPreference = 'Stop'
$address = '127.0.0.1:1347'
$tools = Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealBuildAccelerator/x64'
$executable = [IO.Path]::GetFullPath((Join-Path $tools 'UbaCacheService.exe'))
$cli = Join-Path $tools 'UbaCli.exe'
$logs = Join-Path $env:ProgramData 'Epic/UbaCacheService/Logs'
$lease = Join-Path $logs 'builds.lock'

function Write-CacheLog([string]$message) {
    Add-Content -LiteralPath "$logs/builds.log" -Value "$(Get-Date -Format o) [$PID] $message"
}

function Test-CacheStatus {
    $probe = Start-Process -FilePath $cli -ArgumentList "-cache=$address", '-cachecommand=status' `
        -WindowStyle Hidden -PassThru -RedirectStandardOutput "$logs/status.log" -RedirectStandardError "$logs/status.err"
    if (!$probe.WaitForExit(12000)) {
        $probe.Kill()
        if (!$probe.WaitForExit(2000)) {
            throw 'Timed out stopping the cache status probe'
        }
        Write-CacheLog 'Status timed out after 12 seconds'
        return $false
    }
    if ($probe.ExitCode -ne 0) {
        Write-CacheLog "Status failed with exit code $($probe.ExitCode)"
        return $false
    }
    return $true
}

function Initialize-Cache {
    if ($CapacityGB -lt 1 -or $CapacityGB -gt 100000) {
        throw "Invalid cache capacity $CapacityGB GB"
    }
    if (!(Test-Path -LiteralPath $cli -PathType Leaf) -or !(Test-Path -LiteralPath $executable -PathType Leaf)) {
        throw "Missing UBA tools in $tools"
    }

    $process = $null
    $services = @(Get-CimInstance Win32_Process -Filter "Name='UbaCacheService.exe'")
    $listener = Get-NetTCPConnection -State Listen | Where-Object LocalPort -eq 1347
    if ($services.Count -gt 1 -or ($listener -and $listener.OwningProcess -ne $services[0].ProcessId)) {
        throw 'Cannot identify a unique local UBA service'
    }

    if ($services.Count) {
        $service = $services[0]
        if (!$service.ExecutablePath -or $service.CommandLine -notmatch '^("[^"]+"|\S+)\s+-port=127\.0\.0\.1:1347\s+-capacity=(\d+)\s*$') {
            throw 'Unrecognized UBA service configuration'
        }
        $capacity = [int]$Matches[2]
        $process = Get-Process -Id $service.ProcessId
        if ($process.Path -ne $service.ExecutablePath) {
            throw 'Cache process changed during inspection'
        }
        if ($service.ExecutablePath -eq $executable -and $capacity -eq $CapacityGB -and $listener -and (Test-CacheStatus)) {
            return
        }
        Write-CacheLog "Recovery requested for PID $($process.Id), $($service.ExecutablePath), $capacity GB"
    }

    # Hold the startup mutex until a shared build lock replaces this exclusive lock.
    try {
        $exclusive = [IO.File]::Open($lease, 'OpenOrCreate', 'ReadWrite', 'None')
    }
    catch [IO.IOException] {
        throw 'Cannot acquire exclusive cache access for recovery'
    }
    try {
        if ($process) {
            $connections = Get-NetTCPConnection | Where-Object {
                $_.OwningProcess -eq $process.Id -and $_.State -ne 'Listen'
            }
            if ($connections) {
                throw 'Cache has active connections'
            }
            $process.Kill()
            if (!$process.WaitForExit(5000)) {
                throw 'Cache service did not stop'
            }
        }

        $prefix = "$logs/service-$(Get-Date -Format yyyyMMdd-HHmmss)-$PID"
        # ShellExecute isolates the long-lived service from Ninja's inherited completion pipe.
        $launch = [Diagnostics.ProcessStartInfo]::new("$PSHOME/pwsh.exe")
        $launch.UseShellExecute = $true
        $launch.WindowStyle = 'Hidden'
        foreach ($argument in @('-NoProfile', '-File', "$PSScriptRoot/start_uba_cache.ps1", $executable, $CapacityGB, $prefix)) {
            $launch.ArgumentList.Add($argument)
        }
        Write-CacheLog "Starting $executable, $CapacityGB GB, $prefix.log"
        $launcher = [Diagnostics.Process]::Start($launch)
        if (!$launcher.WaitForExit(5000) -or $launcher.ExitCode -ne 0) {
            throw 'Cache launcher failed'
        }
        $started = Get-CimInstance Win32_Process -Filter "Name='UbaCacheService.exe' AND ParentProcessId=$($launcher.Id)"
        if (!$started -or $started.ExecutablePath -ne $executable -or
            !$started.CommandLine.EndsWith("-port=$address -capacity=$CapacityGB")) {
            throw 'Cache service failed to start'
        }
        $deadline = [DateTime]::UtcNow.AddSeconds(20)
        do {
            $null = Get-Process -Id $started.ProcessId
            if ((Get-NetTCPConnection -State Listen | Where-Object {
                $_.LocalPort -eq 1347 -and $_.OwningProcess -eq $started.ProcessId
            }) -and (Test-CacheStatus)) {
                return
            }
            Start-Sleep -Milliseconds 250
        } while ([DateTime]::UtcNow -lt $deadline)
        throw 'Cache service failed its startup check'
    }
    finally {
        $exclusive.Dispose()
    }
}

function Open-CacheBuild {
    $mutex = [Threading.Mutex]::new($false, 'Global\IOJ-UbaCacheService-1347')
    $locked = $false
    try {
        try {
            $locked = $mutex.WaitOne(30000)
        }
        catch [Threading.AbandonedMutexException] {
            $locked = $true
        }
        if (!$locked) {
            throw 'Timed out waiting for cache startup'
        }
        [void][IO.Directory]::CreateDirectory($logs)
        try {
            Initialize-Cache
            return [IO.File]::Open($lease, 'OpenOrCreate', 'Read', 'Read')
        }
        catch {
            Write-CacheLog "Cache unavailable. $_"
            throw
        }
    }
    finally {
        if ($locked) {
            $mutex.ReleaseMutex()
        }
        $mutex.Dispose()
    }
}

$build = $null
try {
    $build = Open-CacheBuild
}
catch {
    Write-Warning "Building without the UBA cache. $_"
}

try {
    $env:UnrealBuildTool_UnrealBuildAccelerator__Cache = $build ? $address : $null
    $env:UnrealBuildTool_UnrealBuildAccelerator__WriteCache = $build ? 'True' : 'False'
    coj unreal-build @args
    exit $LASTEXITCODE
}
finally {
    if ($build) {
        $build.Dispose()
    }
}
