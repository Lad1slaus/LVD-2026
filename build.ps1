param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$solution = Join-Path $root 'LVD2026.slnx'
if (-not (Test-Path $solution)) {
    throw "Не найдено решение $solution"
}

$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) {
    throw 'Не найден vswhere.exe: Visual Studio не установлена.'
}
$installation = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $installation) {
    throw 'Не найден набор инструментов C++ (MSVC).'
}

$msbuild = Join-Path $installation 'MSBuild\Current\Bin\MSBuild.exe'
if (-not (Test-Path $msbuild)) {
    throw "Не найден MSBuild: $msbuild"
}

# Сборка выполняется тем же движком, что и в Visual Studio, поэтому состояние
# инкрементальной сборки (файлы .tlog) не расходится между способами сборки.
$target = if ($Clean) { '/t:Rebuild' } else { '/t:Build' }

& $msbuild $solution "/p:Configuration=$Configuration" '/p:Platform=Win32' $target /m /v:minimal /nologo
if ($LASTEXITCODE -ne 0) {
    throw "Сборка завершилась с кодом $LASTEXITCODE"
}

$exe = Join-Path $root ('build\Win32\' + $Configuration + '\LVD2026.exe')
if (-not (Test-Path $exe)) {
    throw "Не найден результат сборки: $exe"
}
Write-Host "Собрано: $exe"
