[CmdletBinding(SupportsShouldProcess)]
param()

$ErrorActionPreference = 'Stop'
$project_root = Split-Path -Parent $PSScriptRoot

Get-ChildItem -LiteralPath $project_root -Filter 'CMakeCache.txt' -File -Recurse -Force |
    ForEach-Object {
        if ($PSCmdlet.ShouldProcess($_.FullName, 'Delete CMake cache')) {
            Remove-Item -LiteralPath $_.FullName -Force
        }
    }
