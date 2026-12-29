param(
    [Parameter(Mandatory = $true)][string]$InputDirectory,
    [Parameter(Mandatory = $true)][string]$OutputFile
)

$ErrorActionPreference = 'Stop'
$directory = (Resolve-Path -LiteralPath $InputDirectory).Path
if (Test-Path -LiteralPath $OutputFile) { throw 'Output file already exists' }
$exitFiles = @(Get-ChildItem -LiteralPath $directory -Filter '*.exit.txt' -File | Sort-Object Name)
if ($exitFiles.Count -eq 0) { throw 'No recorded commands found' }
$records = foreach ($file in $exitFiles) {
    $name = $file.Name.Substring(0, $file.Name.Length - '.exit.txt'.Length)
    $stdout = Join-Path $directory "$name.stdout.txt"
    $stderr = Join-Path $directory "$name.stderr.txt"
    if (-not (Test-Path -LiteralPath $stdout -PathType Leaf) -or -not (Test-Path -LiteralPath $stderr -PathType Leaf)) {
        throw "Incomplete output for $name"
    }
    $exitText = (Get-Content -Raw -Encoding UTF8 -LiteralPath $file.FullName).Trim()
    $exitCode = 0
    if (-not [int]::TryParse($exitText, [ref]$exitCode)) { throw "Invalid exit code for $name" }
    [ordered]@{
        name = $name
        exit = $exitCode
        stdout = [string](Get-Content -Raw -Encoding UTF8 -LiteralPath $stdout)
        stderr = [string](Get-Content -Raw -Encoding UTF8 -LiteralPath $stderr)
    }
}
$json = ConvertTo-Json -InputObject @($records) -Depth 6
$absoluteOutput = if ([System.IO.Path]::IsPathRooted($OutputFile)) {
    [System.IO.Path]::GetFullPath($OutputFile)
} else {
    [System.IO.Path]::GetFullPath((Join-Path (Get-Location) $OutputFile))
}
[System.IO.File]::WriteAllText($absoluteOutput, $json + "`n", [System.Text.UTF8Encoding]::new($false))
Write-Output "Recorded $($records.Count) commands in $absoluteOutput"
exit 0
