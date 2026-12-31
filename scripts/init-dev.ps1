$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$missing = foreach ($name in 'IOJ_ROOT', 'VULKAN_SDK') {
    if ([string]::IsNullOrWhiteSpace([Environment]::GetEnvironmentVariable($name))) {
        $name
    }
}

if ($missing -notcontains 'VULKAN_SDK') {
    $vulkan_bin = Join-Path $env:VULKAN_SDK 'Bin'
    if (($env:PATH -split ';') -notcontains $vulkan_bin) {
        $env:PATH += ";$vulkan_bin"
    }
}

if ($missing) {
    throw "Missing environment variables: $($missing -join ', ')"
}
