[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$DistDir
)

$ErrorActionPreference = 'Stop'
$nativeRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$packageRoot = if ([IO.Path]::IsPathRooted($DistDir)) {
    [IO.Path]::GetFullPath($DistDir)
} else {
    [IO.Path]::GetFullPath((Join-Path $nativeRoot $DistDir))
}

# Read-only: also checks a freshly extracted Standard or NTE Login package.
# Content comparison prevents an old notice passing an existence-only check.
$documents = @{
    'README.md' = 'README.md'
    'README.zh-CN.md' = 'README.zh-CN.md'
    'DISCLAIMER.md' = 'DISCLAIMER.md'
    'LICENSE' = 'LICENSE'
    'THIRD-PARTY-NOTICES.txt' = 'docs/THIRD-PARTY-NOTICES.txt'
}
foreach ($name in ($documents.Keys | Sort-Object)) {
    $packaged = Join-Path $packageRoot $name
    if (-not (Test-Path -LiteralPath $packaged -PathType Leaf)) {
        throw "Required package notice missing: $packaged"
    }
    $source = Join-Path $nativeRoot $documents[$name]
    if ((Get-FileHash -LiteralPath $packaged -Algorithm SHA256).Hash -ne
        (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash) {
        throw "Package notice differs from current source: $packaged"
    }
}
Write-Output 'PASS: package READMEs, disclaimer, license and third-party notices match current source.'
