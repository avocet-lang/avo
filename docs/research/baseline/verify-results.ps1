param([Parameter(Mandatory = $true)][string[]]$Results)

$ErrorActionPreference = 'Stop'
$expected = @{
    'version' = 0; 'check-good' = 0; 'test-good' = 0; 'test-existing' = 0
    'check-type-error' = 1; 'check-alias-error' = 1; 'check-syntax-error' = 1
    'check-scoped-error' = 1; 'build-good' = 0; 'run-good' = 0
    'build-trap' = 0; 'run-trap' = 101; 'release-missing-llvm' = 2
    'release-fallback' = 0
}
$optional = @{ 'build-precedence' = 0; 'run-precedence' = 0 }
$problems = [System.Collections.Generic.List[string]]::new()
foreach ($path in $Results) {
    $records = @(Get-Content -Raw -Encoding UTF8 -LiteralPath $path | ConvertFrom-Json)
    $byName = @{}
    foreach ($record in $records) {
        $name = [string]$record.name
        if ((-not $expected.ContainsKey($name) -and -not $optional.ContainsKey($name)) -or $byName.ContainsKey($name)) {
            $problems.Add("${path}: unexpected or duplicate record '$name'")
            continue
        }
        $byName[$name] = $record
        $expectedExit = if ($expected.ContainsKey($name)) { $expected[$name] } else { $optional[$name] }
        if ($record.exit -ne $expectedExit) {
            $problems.Add("${path}: $name exit $($record.exit), expected $expectedExit")
        }
    }
    foreach ($name in $expected.Keys) {
        if (-not $byName.ContainsKey($name)) { $problems.Add("${path}: missing '$name'") }
    }
    if ($byName.ContainsKey('build-precedence') -and -not $byName.ContainsKey('run-precedence')) { $problems.Add("${path}: missing 'run-precedence'") }
    if ($byName.ContainsKey('run-precedence') -and -not $byName.ContainsKey('build-precedence')) { $problems.Add("${path}: missing 'build-precedence'") }
    foreach ($pair in @(@('check-type-error', 'E4001'), @('check-alias-error', 'E2041'), @('check-scoped-error', 'E2044'), @('check-syntax-error', 'E1021,E1020,E1024,E1020'))) {
        if (-not $byName.ContainsKey($pair[0])) { continue }
        try {
            $diagnostic = $byName[$pair[0]].stdout | ConvertFrom-Json
            $codes = @($diagnostic.diagnostics | ForEach-Object { $_.code }) -join ','
            if ($codes -ne $pair[1]) { $problems.Add("${path}: $($pair[0]) codes '$codes', expected '$($pair[1])'") }
        } catch {
            $problems.Add("${path}: $($pair[0]) has invalid diagnostic JSON")
        }
    }
    if ($byName.ContainsKey('run-good') -and ([string]$byName['run-good'].stdout).Trim() -ne '10') { $problems.Add("${path}: unexpected run-good output") }
    if ($byName.ContainsKey('run-precedence') -and ([string]$byName['run-precedence'].stdout).Trim() -ne '24') { $problems.Add("${path}: unexpected run-precedence observation") }
    if ($byName.ContainsKey('run-trap') -and ([string]$byName['run-trap'].stderr) -notmatch 'E3020') { $problems.Add("${path}: run-trap did not report E3020") }
    if ($byName.ContainsKey('release-missing-llvm') -and ([string]$byName['release-missing-llvm'].stderr) -notmatch 'LLVM compiler unavailable') { $problems.Add("${path}: missing LLVM diagnostic") }
    if ($byName.ContainsKey('release-fallback') -and ([string]$byName['release-fallback'].stderr) -notmatch 'falling back to Cranelift') { $problems.Add("${path}: missing fallback warning") }
}
if ($problems.Count) {
    $problems | ForEach-Object { Write-Error -Message $_ -ErrorAction Continue }
    exit 1
}
Write-Output "Baseline observations match in $($Results.Count) result file(s)."
exit 0
