$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$project_root = Split-Path -Parent $PSScriptRoot
git -C $project_root submodule update --init --recursive
if ($LASTEXITCODE -ne 0) {
    throw "Submodule initialization failed with exit code $LASTEXITCODE."
}

$imgui = Join-Path $project_root 'ioj/third_party/imgui'
$prefix = git -C $imgui rev-parse --show-prefix
if ($LASTEXITCODE -ne 0 -or $prefix) {
    throw "Expected an initialized ImGui submodule at $imgui."
}

git -C $imgui sparse-checkout set --no-cone '/*' '!/examples/'
if ($LASTEXITCODE -ne 0) {
    throw "ImGui sparse checkout failed with exit code $LASTEXITCODE."
}
