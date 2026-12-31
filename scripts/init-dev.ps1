if ($args -contains '--help') {
    Write-Output 'Usage: .\scripts\init-dev.ps1 [--help]'
    Write-Output 'Checks IOJ_ROOT and VULKAN_SDK and adds the Vulkan SDK Bin directory to PATH.'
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

$missing = foreach ($name in 'IOJ_ROOT', 'VULKAN_SDK') {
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
