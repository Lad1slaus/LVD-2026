param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',
    [string]$Python = 'python'
)

$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'build.ps1') -Configuration $Configuration
$compiler = Join-Path $PSScriptRoot "build\Win32\$Configuration\LVD2026.exe"
$runner = Join-Path $PSScriptRoot 'tests\stage3\run.py'
& $Python -B -X utf8 $runner --compiler $compiler
exit $LASTEXITCODE
