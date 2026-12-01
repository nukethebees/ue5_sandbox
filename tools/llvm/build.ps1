[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [string]$VSCommonTools,
    [string]$LLVMSource,
    [string]$BuildDir,
    [string]$LLVMRoot = $env:LLVM_ROOT,
    [string]$BootstrapRoot,
    [ValidateRange(1, 256)]
    [int]$Jobs = 24,
    [switch]$TidyOnly,
    [switch]$CompilerOnly,
    [switch]$PolicyDev,
    [switch]$SkipPolicyTests,
    [switch]$Install
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$revision = '3c3e1eeb0ae7030396f01080b4ce520b181406a8'
if ($TidyOnly -and $CompilerOnly) {
    throw '-TidyOnly and -CompilerOnly cannot be combined.'
}
if ($PolicyDev -and ($TidyOnly -or $Install)) {
    throw '-PolicyDev builds and checks the compiler in its development directory. Use the production build for installation.'
}
$ltoMode = if ($PolicyDev) { 'OFF' } else { 'Thin' }
$invocationDirectory = (Get-Location -PSProvider FileSystem).ProviderPath
if ([string]::IsNullOrWhiteSpace($LLVMRoot)) {
    $installedClang = Get-Command clang-cl.exe -CommandType Application -ErrorAction SilentlyContinue
    if ($installedClang) {
        $LLVMRoot = Split-Path (Split-Path $installedClang.Source -Parent) -Parent
    }
}
if (-not [string]::IsNullOrWhiteSpace($LLVMRoot)) {
    $LLVMRoot = [System.IO.Path]::GetFullPath($LLVMRoot, $invocationDirectory)
}
if ([string]::IsNullOrWhiteSpace($LLVMSource)) {
    if ([string]::IsNullOrWhiteSpace($LLVMRoot)) {
        throw 'Pass -LLVMSource and -BuildDir, or provide LLVM_ROOT/an installed clang-cl on PATH to discover them.'
    }
    $LLVMSource = Join-Path (Split-Path $LLVMRoot -Parent) 'llvm-project'
}
$LLVMSource = (Resolve-Path -LiteralPath ([System.IO.Path]::GetFullPath($LLVMSource, $invocationDirectory))).Path
$workspace = if ($LLVMRoot) { Split-Path $LLVMRoot -Parent } else { Split-Path $LLVMSource -Parent }
if ($PolicyDev -and [string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path $workspace 'build-policy-dev'
}
if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $matchingBuilds = @(foreach ($directory in Get-ChildItem -LiteralPath $workspace -Directory) {
        $cache = Join-Path $directory.FullName 'CMakeCache.txt'
        if (-not (Test-Path -LiteralPath $cache -PathType Leaf)) { continue }
        $cacheSource = $null
        $cacheInstall = $null
        $cacheLto = $null
        foreach ($line in Get-Content -LiteralPath $cache) {
            if ($line -match '^CMAKE_HOME_DIRECTORY:[^=]+=(.+)$') { $cacheSource = $Matches[1] }
            if ($line -match '^CMAKE_INSTALL_PREFIX:[^=]+=(.+)$') { $cacheInstall = $Matches[1] }
            if ($line -match '^LLVM_ENABLE_LTO:[^=]+=(.+)$') { $cacheLto = $Matches[1] }
        }
        if ($cacheSource -and $cacheInstall -and $cacheLto -eq 'Thin' -and
            [System.IO.Path]::GetFullPath($cacheSource) -eq (Join-Path $LLVMSource 'llvm') -and
            (!$LLVMRoot -or [System.IO.Path]::GetFullPath($cacheInstall) -eq $LLVMRoot)) {
            $directory.FullName
        }
    })
    if ($matchingBuilds.Count -gt 1) {
        throw "Multiple matching LLVM build directories; select one with -BuildDir: $($matchingBuilds -join ', ')"
    }
    $BuildDir = if ($matchingBuilds.Count -eq 1) { $matchingBuilds[0] } else { Join-Path $workspace 'build' }
}
$BuildDir = [System.IO.Path]::GetFullPath($BuildDir, $invocationDirectory)
$cacheFile = Join-Path $BuildDir 'CMakeCache.txt'
if ((Test-Path -LiteralPath $cacheFile) -and
    -not (Select-String -LiteralPath $cacheFile -Pattern "^LLVM_ENABLE_LTO:[^=]+=$ltoMode$" -Quiet)) {
    throw "Select a separate -BuildDir for LLVM_ENABLE_LTO=$ltoMode. The existing cache at $cacheFile uses a different mode."
}
if ($Install -and [string]::IsNullOrWhiteSpace($LLVMRoot)) {
    throw '-Install requires -LLVMRoot, LLVM_ROOT, or an installed clang-cl on PATH.'
}
Write-Host "LLVM source: $LLVMSource"
Write-Host "LLVM build: $BuildDir (LTO=$ltoMode)"
Write-Host "LLVM installation: $LLVMRoot"
$actualRevision = & git -C $LLVMSource rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or $actualRevision -ne $revision) {
    throw "Expected LLVM revision $revision. Updating LLVM is an explicit infrastructure task."
}
if (-not [string]::IsNullOrWhiteSpace($VSCommonTools)) {
    $vsDevCmd = Join-Path ([System.IO.Path]::GetFullPath($VSCommonTools, $invocationDirectory)) 'VsDevCmd.bat'
    if (-not (Test-Path -LiteralPath $vsDevCmd -PathType Leaf)) {
        throw "VSCommonTools must contain VsDevCmd.bat: $VSCommonTools"
    }
    $previousSetup = $env:IOJ_LLVM_VSDEVCMD
    try {
        $env:IOJ_LLVM_VSDEVCMD = $vsDevCmd
        $developerEnvironment = & $env:ComSpec /d /v:off /s /c '""%IOJ_LLVM_VSDEVCMD%" -no_logo -arch=x64 -host_arch=x64 -vcvars_ver=14.50.35717 -winsdk=10.0.22621.0 >nul && set"'
        if ($LASTEXITCODE -ne 0) { throw "VsDevCmd.bat failed with exit code $LASTEXITCODE." }
        foreach ($line in $developerEnvironment) {
            if ($line -match '^([^=]+)=(.*)$') {
                [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
            }
        }
    } finally {
        $env:IOJ_LLVM_VSDEVCMD = $previousSetup
    }
}
if ($env:VSCMD_ARG_HOST_ARCH -ne 'x64' -or $env:VSCMD_ARG_TGT_ARCH -ne 'x64' -or
    $env:VCToolsVersion -notmatch '^14\.50\.35717[\\/]?$' -or
    $env:WindowsSDKVersion -notmatch '^10\.0\.22621\.0[\\/]?$') {
    throw 'Pass -VSCommonTools pointing to Common7/Tools with MSVC 14.50.35717 and Windows SDK 10.0.22621.0 installed, or load that x64 developer environment first.'
}
if ([string]::IsNullOrWhiteSpace($BootstrapRoot)) {
    $BootstrapRoot = Join-Path $env:VCINSTALLDIR 'Tools/Llvm/x64'
}
$BootstrapRoot = [System.IO.Path]::GetFullPath($BootstrapRoot, $invocationDirectory)
foreach ($tool in @('clang-cl.exe', 'lld-link.exe', 'llvm-lib.exe', 'llvm-ranlib.exe')) {
    if (-not (Test-Path -LiteralPath (Join-Path $BootstrapRoot "bin/$tool") -PathType Leaf)) {
        throw "Bootstrap toolchain is missing $tool under $BootstrapRoot."
    }
}
Write-Host "Bootstrap LLVM: $BootstrapRoot"
# Each patch is independently either pristine or fully applied.
$patches = @(
    '0002-fix-analyzer-control-dependency-lifetime.patch',
    '0004-add-ioj-clang-policy.patch',
    '0005-add-ioj-diagnostic-tables.patch',
    '0006-define-ioj-policy-preprocessor-marker.patch'
)
$applied = @()
$pending = @()
foreach ($name in $patches) {
    $patch = Join-Path $PSScriptRoot "patches/$name"
    & git -C $LLVMSource apply --reverse --check $patch 2>$null
    if ($LASTEXITCODE -eq 0) {
        $applied += $patch
        Write-Host "Already applied: $name"
        continue
    }
    & git -C $LLVMSource apply --check $patch
    if ($LASTEXITCODE -ne 0) { throw "Unexpected LLVM source state for $name." }
    $pending += $patch
}

# Compare against an index containing only HEAD and the already-applied owned
# patches. This also rejects unrelated edits within a patched file.
$previousIndex = $env:GIT_INDEX_FILE
$projectSource = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
if (-not [System.IO.Path]::IsPathFullyQualified([string]$env:IOJ_ROOT)) {
    throw 'Set IOJ_ROOT to the absolute shared tools and temporary files root.'
}
$worktreeTemp = Join-Path $env:IOJ_ROOT "tmp/$(Split-Path -Leaf $projectSource)"
$null = New-Item -ItemType Directory -Path $worktreeTemp -Force
$temporaryIndex = Join-Path $worktreeTemp ([System.IO.Path]::GetRandomFileName())
try {
    $env:GIT_INDEX_FILE = $temporaryIndex
    & git -C $LLVMSource read-tree HEAD
    if ($LASTEXITCODE -ne 0) { throw 'Cannot inspect LLVM source state.' }
    foreach ($patch in $applied) {
        & git -C $LLVMSource apply --cached $patch
        if ($LASTEXITCODE -ne 0) { throw "Cannot reconstruct expected source state for $patch." }
    }
    & git -C $LLVMSource diff --quiet
    if ($LASTEXITCODE -ne 0) { throw 'LLVM checkout has unexpected tracked edits. Use a clean pinned checkout.' }
    $untracked = & git -C $LLVMSource ls-files --others --exclude-standard
    if ($LASTEXITCODE -ne 0 -or $untracked) { throw "LLVM checkout has unexpected untracked files: $untracked" }
} finally {
    $env:GIT_INDEX_FILE = $previousIndex
    Remove-Item -LiteralPath $temporaryIndex -Force -ErrorAction SilentlyContinue
}
foreach ($patch in $pending) {
    & git -C $LLVMSource apply $patch
    if ($LASTEXITCODE -ne 0) { throw "Failed to apply $patch." }
}

$policySource = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot 'policy')).Path
$runtimeTools = @(
    "-DCMAKE_LINKER:FILEPATH=$(Join-Path $env:VCToolsInstallDir 'bin/Hostx64/x64/link.exe')",
    "-DCMAKE_MT:FILEPATH=$(Join-Path $env:WindowsSdkDir 'bin/10.0.22621.0/x64/mt.exe')"
) -join ';'
$configureArgs = @(
    '-S', (Join-Path $LLVMSource 'llvm'), '-B', $BuildDir, '-G', 'Ninja',
    '-DCMAKE_BUILD_TYPE=Release',
    "-DCMAKE_C_COMPILER:FILEPATH=$(Join-Path $BootstrapRoot 'bin/clang-cl.exe')",
    "-DCMAKE_CXX_COMPILER:FILEPATH=$(Join-Path $BootstrapRoot 'bin/clang-cl.exe')",
    "-DCMAKE_LINKER:FILEPATH=$(Join-Path $BootstrapRoot 'bin/lld-link.exe')",
    "-DCMAKE_AR:FILEPATH=$(Join-Path $BootstrapRoot 'bin/llvm-lib.exe')",
    "-DCMAKE_RANLIB:FILEPATH=$(Join-Path $BootstrapRoot 'bin/llvm-ranlib.exe')",
    '-DCMAKE_C_FLAGS_INIT=/clang:-march=native', '-DCMAKE_CXX_FLAGS_INIT=/clang:-march=native',
    "-DLLVM_ENABLE_LTO=$ltoMode", '-DLLVM_PARALLEL_LINK_JOBS=1',
    '-DLLVM_ENABLE_PROJECTS=clang;clang-tools-extra;lld', '-DLLVM_TARGETS_TO_BUILD=X86',
    '-DCLANG_ENABLE_CIR=OFF',
    '-DLLVM_ENABLE_RUNTIMES=compiler-rt', '-DLLVM_ENABLE_PER_TARGET_RUNTIME_DIR=OFF',
    "-DBUILTINS_CMAKE_ARGS:STRING=$runtimeTools", "-DRUNTIMES_CMAKE_ARGS:STRING=$runtimeTools",
    '-DCOMPILER_RT_DEFAULT_TARGET_ONLY=ON', '-DCOMPILER_RT_SANITIZERS_TO_BUILD=asan',
    '-DCOMPILER_RT_BUILD_SANITIZERS=ON', '-DCOMPILER_RT_INCLUDE_TESTS=OFF',
    '-DCOMPILER_RT_BUILD_XRAY=OFF', '-DCOMPILER_RT_BUILD_LIBFUZZER=OFF',
    '-DCOMPILER_RT_BUILD_PROFILE=OFF', '-DCOMPILER_RT_BUILD_CTX_PROFILE=OFF',
    '-DCOMPILER_RT_BUILD_MEMPROF=OFF', '-DCOMPILER_RT_BUILD_COPYPROF=OFF',
    '-DCOMPILER_RT_BUILD_ORC=OFF', '-DCOMPILER_RT_BUILD_GWP_ASAN=OFF',
    '-DLLVM_ENABLE_ASSERTIONS=OFF', '-DLLVM_ENABLE_PDB=ON',
    '-DLLVM_ENABLE_EH=OFF', '-DLLVM_ENABLE_RTTI=OFF',
    '-DLLVM_ENABLE_PLUGINS=OFF', '-DLLVM_EXPORT_SYMBOLS_FOR_PLUGINS=OFF',
    '-DCLANG_PLUGIN_SUPPORT=OFF', '-DCLANG_TOOLS_EXTRA_INCLUDE_TESTS=OFF',
    '-DLLVM_INCLUDE_EXAMPLES=OFF', '-DLLVM_INCLUDE_BENCHMARKS=OFF',
    "-DIOJ_POLICY_SOURCE_DIR:PATH=$policySource"
)
if (-not [string]::IsNullOrWhiteSpace($LLVMRoot)) {
    $configureArgs += "-DCMAKE_INSTALL_PREFIX=$LLVMRoot"
}
& cmake @configureArgs
if ($LASTEXITCODE -ne 0) { throw 'LLVM configure failed.' }

[string[]]$buildTargets = if ($PolicyDev) {
    @('clang')
} elseif ($TidyOnly) {
    @('clang-tidy')
} else {
    @('clang', 'clang-format', 'clang-scan-deps', 'llvm-ar', 'llvm-lib', 'llvm-nm', 'llvm-readobj', 'lld')
    if (-not $CompilerOnly) { @('clang-tidy', 'runtimes') }
}
& cmake --build $BuildDir --target @buildTargets --parallel $Jobs
if ($LASTEXITCODE -ne 0) { throw 'LLVM toolchain build failed.' }

if (-not $TidyOnly -and -not $SkipPolicyTests) {
    $previousTemp = $env:TEMP
    $previousTmp = $env:TMP
    try {
        $env:TEMP = $worktreeTemp
        $env:TMP = $worktreeTemp
        & python (Join-Path $policySource 'audit.py') --build-dir $BuildDir --self-check-compiler (Join-Path $BuildDir 'bin/clang-cl.exe')
        if ($LASTEXITCODE -ne 0) { throw 'IOJ compiler policy self-audit failed; installation is blocked.' }
        & python (Join-Path $policySource 'tests/run.py') --compiler (Join-Path $BuildDir 'bin/clang.exe')
        if ($LASTEXITCODE -ne 0) { throw 'IOJ compiler policy regression tests failed; installation is blocked.' }
    } finally {
        $env:TEMP = $previousTemp
        $env:TMP = $previousTmp
    }
}

if (-not $CompilerOnly -and -not $PolicyDev) {
    $tidy = Join-Path $BuildDir 'bin/clang-tidy.exe'
    & $tidy --verify-config "--config-file=$(Join-Path $projectSource 'native/.clang-tidy')"
    if ($LASTEXITCODE -ne 0) { throw 'Upstream clang-tidy rejected the native audit configuration.' }
}

if ($Install) {
    $installComponents = if ($TidyOnly) {
        @('clang-tidy')
    } else {
        @('clang', 'clang-resource-headers', 'clang-format', 'clang-scan-deps',
            'llvm-ar', 'llvm-lib', 'llvm-nm', 'llvm-readobj', 'lld')
        if (-not $CompilerOnly) { @('clang-tidy', 'builtins', 'runtimes') }
    }
    foreach ($component in $installComponents) {
        & cmake --install $BuildDir --component $component
        if ($LASTEXITCODE -ne 0) { throw "LLVM component install failed: $component" }
    }
    $installedTools = if ($TidyOnly) {
        @('clang-tidy.exe', 'run-clang-tidy')
    } else {
        @('clang.exe', 'clang-cl.exe', 'clang-format.exe', 'clang-scan-deps.exe',
            'llvm-ar.exe', 'llvm-lib.exe', 'llvm-nm.exe', 'llvm-readobj.exe', 'lld.exe', 'lld-link.exe')
        if (-not $CompilerOnly) { @('clang-tidy.exe', 'run-clang-tidy') }
    }
    foreach ($tool in $installedTools) {
        if (-not (Test-Path -LiteralPath (Join-Path $LLVMRoot "bin/$tool") -PathType Leaf)) {
            throw "Installed toolchain is missing $tool."
        }
        $builtTool = if ($tool -eq 'run-clang-tidy') {
            Join-Path $LLVMSource 'clang-tools-extra/clang-tidy/tool/run-clang-tidy.py'
        } else {
            Join-Path $BuildDir "bin/$tool"
        }
        if ((Get-FileHash -LiteralPath (Join-Path $LLVMRoot "bin/$tool")).Hash -ne
            (Get-FileHash -LiteralPath $builtTool).Hash) {
            throw "Installed $tool does not match the newly built executable."
        }
    }
    if ($TidyOnly) {
        Write-Host "Verified clang-tidy installation: $LLVMRoot"
        return
    }
    $resourceDirectory = & (Join-Path $LLVMRoot 'bin/clang.exe') -print-resource-dir
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath (Join-Path $resourceDirectory 'include/stddef.h'))) {
        throw 'Installed toolchain is missing Clang resource headers.'
    }
    if ($CompilerOnly) {
        Write-Host "Verified compiler installation (tidy and runtimes deferred): $LLVMRoot"
        return
    }
    foreach ($runtime in @('clang_rt.asan_dynamic-x86_64.dll', 'clang_rt.asan_dynamic-x86_64.lib',
            'clang_rt.asan_dynamic_runtime_thunk-x86_64.lib')) {
        if (-not (Test-Path -LiteralPath (Join-Path $resourceDirectory "lib/windows/$runtime") -PathType Leaf)) {
            throw "Installed toolchain is missing the Windows AddressSanitizer artifact $runtime."
        }
    }
    Write-Host "Verified LLVM toolchain installation: $LLVMRoot"
}
