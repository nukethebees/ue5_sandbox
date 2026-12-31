#Requires -Version 7.0
param(
    [Parameter(ValueFromRemainingArguments)]
    [string[]]$Tools
)

$ErrorActionPreference = 'Stop'
$availableTools = @('lispb', 'coj', 'benchmark-tools')
if ($Tools -contains '--help') {
    'Usage: .\scripts\CompileTools.ps1 [--help] [tools...]'
    ''
    'Available tools:'
    foreach ($tool in $availableTools) {
        "  $tool"
    }
    ''
    'Omit tool names to compile all tools.'
    return
}

if (-not $Tools) {
    $Tools = $availableTools
}

$project_root = Split-Path -Parent $PSScriptRoot
$hostPrefix = Join-Path $project_root 'out/host-tools'
$bin = Join-Path $hostPrefix 'bin'
$workspace = Join-Path $project_root 'tools/rust'
$cargoTarget = Join-Path $workspace 'target'
New-Item -ItemType Directory -Path $bin -Force | Out-Null

Push-Location $project_root
try {
    switch ($Tools) {
        'lispb' {
            cmake --preset win-x64-clangcl-release
            if ($LASTEXITCODE) { throw 'LispB configuration failed' }

            cmake --build --preset win-x64-clangcl-release --target lispb-executable
            if ($LASTEXITCODE) { throw 'LispB build failed' }

            cmake --install out/build/win-x64-clangcl-release --component lispb --prefix "$hostPrefix"
            if ($LASTEXITCODE) { throw 'LispB installation failed' }
        }
        { $_ -in 'coj', 'benchmark-tools' } {
            $package = $_.ToLowerInvariant()
            $previousIncremental = $env:CARGO_INCREMENTAL
            Push-Location $workspace
            try {
                $env:CARGO_INCREMENTAL = '1'
                cargo build --locked --release --package $package --target-dir "$cargoTarget"
                if ($LASTEXITCODE) { throw "$package build failed" }

                Copy-Item -LiteralPath "$cargoTarget/release/$package.exe" -Destination $bin -Force
            } finally {
                $env:CARGO_INCREMENTAL = $previousIncremental
                Pop-Location
            }
        }
        default { throw "Unknown tool '$_'" }
    }
} finally {
    Pop-Location
}
