if ($args -contains '--help') {
    Write-Output 'Usage: .\scripts\init-dev.ps1 [--help] [--print]'
    Write-Output 'Checks IOJ_ROOT and VULKAN_SDK and adds the Vulkan SDK Bin directory to PATH.'
    Write-Output '--print  Print project paths after successful setup.'
    return
}

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function set_path([string]$path) {
    if (($env:PATH -split ';') -notcontains $path) {
        $env:PATH += ";$path"
        Write-Host "Added $path to PATH"
    }
}

$projectPaths = 'IOJ_ROOT', 'VULKAN_SDK', 'LLVM_ROOT'
$missing = foreach ($name in $projectPaths) {
    if ([string]::IsNullOrWhiteSpace([Environment]::GetEnvironmentVariable($name))) {
        $name
    }
}

if ($missing -notcontains 'VULKAN_SDK') {
    set_path (Join-Path $env:VULKAN_SDK 'Bin')
}

if ($missing) {
    throw "Missing environment variables: $($missing -join ', ')"
}

if ($args -contains '--print') {
    Write-Output "Printing $($projectPaths.Count) project paths:"
    foreach ($name in $projectPaths) {
        Write-Output "${name}: '$([Environment]::GetEnvironmentVariable($name))'"
    }
}
