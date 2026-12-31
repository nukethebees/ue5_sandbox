$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$missing = foreach ($name in 'IOJ_ROOT', 'VULKAN_SDK') {
    if ([string]::IsNullOrWhiteSpace([Environment]::GetEnvironmentVariable($name))) {
        $name
    }
}

if ($missing) {
    throw "Missing environment variables: $($missing -join ', ')"
}
