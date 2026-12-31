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
