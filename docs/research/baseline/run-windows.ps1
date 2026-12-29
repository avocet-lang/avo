param(
    [Parameter(Mandatory = $true)][string]$Compiler,
    [Parameter(Mandatory = $true)][string]$OutputDirectory,
    [string]$ExistingTest = '../avocet/tests/ui/pass/alpha3_col_06_while_sum.avo'
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
Set-Location $root
$compilerPath = (Resolve-Path -LiteralPath $Compiler).Path
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Output directory already exists' }
New-Item -ItemType Directory -Path $OutputDirectory | Out-Null
$outputPath = (Resolve-Path -LiteralPath $OutputDirectory).Path
$scratch = Join-Path ([System.IO.Path]::GetTempPath()) ('avo-week03-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
$case = 'docs/research/baseline/cases'

function Invoke-Recorded([string]$Name, [string]$Exe, [string[]]$Arguments) {
    & $Exe @Arguments 1> (Join-Path $outputPath "$Name.stdout.txt") 2> (Join-Path $outputPath "$Name.stderr.txt")
    $code = $LASTEXITCODE
    [System.IO.File]::WriteAllText((Join-Path $outputPath "$Name.exit.txt"), "$code`n", [System.Text.UTF8Encoding]::new($false))
    return $code
}

$null = Invoke-Recorded 'version' $compilerPath @('--version')
$null = Invoke-Recorded 'check-good' $compilerPath @('check', "$case/good.avo")
$null = Invoke-Recorded 'test-good' $compilerPath @('test', "$case/good.avo")
$null = Invoke-Recorded 'test-existing' $compilerPath @('test', $ExistingTest)
$null = Invoke-Recorded 'check-type-error' $compilerPath @('check', '--error-format', 'ai-json', "$case/type-error.avo")
$null = Invoke-Recorded 'check-alias-error' $compilerPath @('check', '--error-format', 'ai-json', "$case/alias-error.avo")
$null = Invoke-Recorded 'check-syntax-error' $compilerPath @('check', '--error-format', 'ai-json', "$case/syntax-error.avo")
$null = Invoke-Recorded 'check-scoped-error' $compilerPath @('check', '--error-format', 'ai-json', "$case/scoped-error.avo")
$good = Join-Path $scratch 'good.exe'
$trap = Join-Path $scratch 'trap.exe'
$goodCode = Invoke-Recorded 'build-good' $compilerPath @('build', "$case/good.avo", '-o', $good)
if ($goodCode -eq 0 -and (Test-Path -LiteralPath $good)) { $null = Invoke-Recorded 'run-good' $good @() }
$trapCode = Invoke-Recorded 'build-trap' $compilerPath @('build', "$case/trap.avo", '-o', $trap)
if ($trapCode -eq 0 -and (Test-Path -LiteralPath $trap)) { $null = Invoke-Recorded 'run-trap' $trap @() }
$precedence = Join-Path $scratch 'precedence.exe'
$precedenceCode = Invoke-Recorded 'build-precedence' $compilerPath @('build', "$case/precedence.avo", '-o', $precedence)
if ($precedenceCode -eq 0 -and (Test-Path -LiteralPath $precedence)) { $null = Invoke-Recorded 'run-precedence' $precedence @() }
$previousLlvmClang = $env:AVOCET_LLVM_CLANG
try {
    $env:AVOCET_LLVM_CLANG = Join-Path $scratch 'missing-clang'
    $null = Invoke-Recorded 'release-missing-llvm' $compilerPath @('build', '--release', "$case/good.avo", '-o', (Join-Path $scratch 'strict.exe'))
    $null = Invoke-Recorded 'release-fallback' $compilerPath @('build', '--release', '--allow-cranelift-fallback', "$case/good.avo", '-o', (Join-Path $scratch 'fallback.exe'))
} finally {
    $env:AVOCET_LLVM_CLANG = $previousLlvmClang
}
Write-Output "Results: $outputPath; scratch: $scratch"
