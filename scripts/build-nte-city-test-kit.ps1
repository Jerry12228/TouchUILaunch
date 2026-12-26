[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][ValidatePattern('^[A-Za-z0-9_.-]+$')][string]$KitId,
    [ValidateSet('NativeKeys','Navigation','NitsaButton')][string]$Comparison='NativeKeys'
)

$ErrorActionPreference = 'Stop'
$nativeRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
Push-Location $nativeRoot
try {
    $sourceCommit = (& git rev-parse HEAD).Trim()
    if ($LASTEXITCODE) { throw 'Cannot identify source commit.' }
    $sourceChanges = & git status --porcelain
    if ($sourceChanges) { throw 'Commit the intended source changes before building a reproducible test kit.' }
    $kitDirectory = Join-Path $nativeRoot "dist/$KitId"
    $archivePath = Join-Path $nativeRoot "dist/$KitId.zip"
    if ((Test-Path -LiteralPath $kitDirectory) -or (Test-Path -LiteralPath $archivePath)) { throw 'Kit output already exists; choose a new KitId.' }
    $template = Join-Path $PSScriptRoot 'nte-city-test-kit'
    New-Item -ItemType Directory -Path $kitDirectory | Out-Null
    if ($Comparison -eq 'NitsaButton') {
        $variants = @(@{ folder='Nitsa-button-fix'; policy='ON'; navigation='ON'; hud='ON' })
        $instructions='TESTING-nitsa-button.zh-CN.md'
        $resultsTemplate='RESULTS-nitsa-button.txt'
    } elseif ($Comparison -eq 'Navigation') {
        $variants = @(
            @{ folder='A-forced-touch'; policy='ON'; navigation='ON' },
            @{ folder='B-native-navigation'; policy='ON'; navigation='OFF' }
        )
        $instructions='TESTING-navigation.zh-CN.md'
        $resultsTemplate='RESULTS-navigation.txt'
    } else {
        $variants = @(
            @{ folder='A-control'; policy='OFF'; navigation='ON' },
            @{ folder='B-native-key'; policy='ON'; navigation='ON' }
        )
        $instructions='TESTING.zh-CN.md'
        $resultsTemplate='RESULTS.txt'
    }
    foreach ($variant in $variants) {
        $variant.id="$KitId-$($variant.folder)-g$($sourceCommit.Substring(0,7))"
        if (-not $variant.ContainsKey('hud')) { $variant.hud='OFF' }
    }
    $summaries = @()
    foreach ($variant in $variants) {
        $buildDirectory = Join-Path $nativeRoot "build/$KitId/$($variant.folder)"
        if (Test-Path -LiteralPath $buildDirectory) { throw 'Build directory already exists; choose a new KitId.' }
        $packageDirectory = Join-Path $kitDirectory $variant.folder
        & cmake -S $nativeRoot -B $buildDirectory -G 'Visual Studio 17 2022' -A x64 `
            -DTOUCHUI_ENABLE_EXTERNAL_SAMPLES=OFF "-DTOUCHUI_DIAGNOSTIC_BUILD_ID=$($variant.id)" `
            "-DTOUCHUI_NTE_CITY_PRESERVE_KEYS=$($variant.policy)" `
            "-DTOUCHUI_NTE_FORCE_TOUCH_NAVIGATION=$($variant.navigation)" `
            "-DTOUCHUI_NTE_NITSA_PANEL_FIX=$($variant.hud)"
        if ($LASTEXITCODE) { throw "Configure failed for $($variant.folder)." }
        & cmake --build $buildDirectory --config Release -- /m:1 /v:minimal
        if ($LASTEXITCODE) { throw "Build failed for $($variant.folder)." }
        & cmake --install $buildDirectory --config Release --prefix $packageDirectory
        if ($LASTEXITCODE) { throw "Install failed for $($variant.folder)." }
        & (Join-Path $PSScriptRoot 'test.ps1') -BuildDir $buildDirectory -DistDir $packageDirectory
        if ($LASTEXITCODE) { throw "Verification failed for $($variant.folder)." }
        foreach ($name in 'Run-Test.cmd','Collect-Logs.cmd') {
            [IO.File]::Copy((Join-Path $template $name),(Join-Path $packageDirectory $name),$false)
        }
        [IO.File]::Copy((Join-Path $template $resultsTemplate),(Join-Path $packageDirectory 'RESULTS.txt'),$false)
        [IO.File]::WriteAllText((Join-Path $packageDirectory 'BUILD-ID.txt'),$variant.id+"`r`n",[Text.Encoding]::ASCII)
        $artifacts = foreach ($name in 'TouchUILaunch.exe','TouchUILaunch.dll') {
            $artifactPath = Join-Path $packageDirectory $name
            $artifactBytes = [IO.File]::ReadAllBytes($artifactPath)
            if ([Text.Encoding]::ASCII.GetString($artifactBytes).IndexOf($variant.id,[StringComparison]::Ordinal) -lt 0) {
                throw "Build ID missing from $name in $($variant.folder)."
            }
            [ordered]@{ name=$name; bytes=$artifactBytes.Length; sha256=(Get-FileHash -LiteralPath $artifactPath -Algorithm SHA256).Hash.ToLowerInvariant() }
        }
        $manifest = [ordered]@{ build_id=$variant.id; source_commit=$sourceCommit; preserve_native_swing=$variant.policy;
            comparison=$Comparison; force_touch_navigation=$variant.navigation; nitsa_panel_fix=$variant.hud;
            navigation_policy=$(if ($variant.navigation -eq 'ON') {'force-touch'} else {'preserve-game-request'});
            route='--NTE --nte-official --game <selected HTGame.exe> --log'; verification='22 CTest cases plus standard CLI/package/boundary checks';
            live_acceptance='pending; no Nitsa gameplay test performed'; artifacts=@($artifacts) }
        $manifest | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $packageDirectory 'manifest.json') -Encoding utf8
        $summaries += $manifest
    }
    [IO.File]::Copy((Join-Path $template $instructions),(Join-Path $kitDirectory 'TESTING.zh-CN.md'),$false)
    ConvertTo-Json -InputObject @($summaries) -Depth 7 | Set-Content -LiteralPath (Join-Path $kitDirectory 'test-kit.json') -Encoding utf8
    $verifiedCommit = (& git rev-parse HEAD).Trim()
    $sourceChanges = & git status --porcelain
    if ($verifiedCommit -ne $sourceCommit -or $sourceChanges) { throw 'Source changed during kit construction; artifacts retained without publishing an archive.' }
    $sourceArchive = Join-Path $kitDirectory "source-g$($sourceCommit.Substring(0,7)).zip"
    & git archive --format=zip "--output=$sourceArchive" $sourceCommit -- CMakeLists.txt CMakePresets.json `
        LICENSE README.md README.zh-CN.md DISCLAIMER.md common docs games launcher payload scripts third_party
    if ($LASTEXITCODE) { throw 'Cannot package the corresponding source snapshot.' }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::CreateFromDirectory($kitDirectory,$archivePath,[IO.Compression.CompressionLevel]::Optimal,$true)
    $archiveHash = (Get-FileHash -LiteralPath $archivePath -Algorithm SHA256).Hash.ToLowerInvariant()
    [IO.File]::WriteAllText($archivePath+'.sha256',$archiveHash+'  '+[IO.Path]::GetFileName($archivePath)+"`r`n",[Text.Encoding]::ASCII)
    Write-Output "Test kit: $archivePath"
    Get-FileHash -LiteralPath $archivePath -Algorithm SHA256 | Format-List
} finally { Pop-Location }
