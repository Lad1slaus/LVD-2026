param(
    [string]$Compiler = 'build\Win32\Debug\LVD2026.exe'
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$testRun = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$work = Join-Path $root "build\Win32\tests-$testRun"
New-Item -ItemType Directory -Force -Path $work | Out-Null

$compilerPath = Join-Path $root $Compiler
if (-not (Test-Path $compilerPath)) {
    throw "Не найден компилятор: $compilerPath. Сначала выполните build.ps1."
}

$manifest = Get-Content (Join-Path $root 'tests\cases.txt') -Encoding UTF8 |
    Where-Object { $_ -notmatch '^\s*#' -and $_.Trim() -ne '' }

$passed = 0
$failed = 0
$report = @()
$report += 'ПРОТОКОЛ ТЕСТИРОВАНИЯ КОМПИЛЯТОРА LVD-2026'
$report += ('Дата: ' + (Get-Date -Format 'dd.MM.yyyy HH:mm:ss'))
$report += ''

$syntaxCodes = @('E201', 'E201', 'E202', 'E203', 'E204', 'E205')
$stdoutFile = Join-Path $work 'result.out'
$errFile = Join-Path $work 'result.err'
$out = Join-Path $work 'result.asm'
$log = Join-Path $work 'result.log'

foreach ($line in $manifest) {
    $fields = $line -split "`t"
    $file = $fields[0]
    $expectedExit = [int]$fields[1]
    $expectedCode = $fields[2]

    $input = Join-Path $root ('tests\cases\' + $file)

    $ErrorActionPreference = 'Continue'
    & $compilerPath ('-in:' + $input) ('-out:' + $out) ('-log:' + $log) > $stdoutFile 2> $errFile
    $actualExit = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'

    $stderr = ''
    if (Test-Path $errFile) {
        $stderr = Get-Content $errFile -Encoding UTF8 -Raw
        if ($null -eq $stderr) { $stderr = '' }
    }

    $actualCode = '-'
    $match = [regex]::Match($stderr, '(E\d{3}|W\d{3}|R\d{3})')
    if ($match.Success) {
        $actualCode = $match.Groups[1].Value
    }
    elseif ($stderr -match '(?m)^(60[0-5]): ') {
        $actualCode = $syntaxCodes[([int]$Matches[1] - 600)]
    }

    $ok = ($actualExit -eq $expectedExit) -and ($actualCode -eq $expectedCode)
    if ($ok) { $passed++ } else { $failed++ }

    $status = if ($ok) { 'OK  ' } else { 'FAIL' }
    $report += ('{0} {1,-30} ожидалось: возврат {2}, код {3}; получено: возврат {4}, код {5}' -f `
            $status, $file, $expectedExit, $expectedCode, $actualExit, $actualCode)
    if (-not $ok) {
        $first = ($stderr -split "`n" | Select-Object -First 2) -join ' '
        $report += ('     сообщение: ' + $first.Trim())
    }
}

$report += ''
$report += ('Итого: успешно {0}, с ошибками {1}, всего {2}' -f $passed, $failed, ($passed + $failed))

$reportPath = Join-Path $root 'build\tests-report.txt'
$report -join "`r`n" | Out-File -FilePath $reportPath -Encoding UTF8
$report | ForEach-Object { Write-Host $_ }

if ($failed -gt 0) {
    exit 1
}
exit 0
