param([string]$Output = (Join-Path $PSScriptRoot 'dist'))
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$Output = [System.IO.Path]::GetFullPath($Output)
if (Test-Path $Output) { throw "Output directory already exists: $Output. Choose a new directory." }
$fixture = Join-Path $PSScriptRoot 'fixtures/Gaggia-WP53-Passive-USB-Bench.zip'
& dotnet run --project (Join-Path $PSScriptRoot 'tests/Gaggia.Flasher.Tests.csproj') -c Release -- $fixture
if ($LASTEXITCODE -ne 0) { throw 'Validation tests failed' }
$app = Join-Path $Output 'GaggiaFlasher'
& dotnet publish (Join-Path $PSScriptRoot 'src/Gaggia.Flasher.csproj') -c Release -r win-x64 --self-contained true -o $app
if ($LASTEXITCODE -ne 0) { throw 'Windows publish failed' }
if (!(Test-Path (Join-Path $app 'GaggiaFlasher.exe'))) { throw 'Expected executable missing' }
$stage = Join-Path ([System.IO.Path]::GetTempPath()) ('gaggia-esptool-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stage | Out-Null
try {
    $asset = 'esptool-v4.9.0-windows-amd64.zip'
    $api = Invoke-RestMethod -Uri 'https://api.github.com/repos/espressif/esptool/releases/tags/v4.9.0' -Headers @{'User-Agent'='GaggiaFlasher-build/1.0'}
    $matches = @($api.assets | Where-Object name -eq $asset)
    if ($matches.Count -ne 1) { throw 'Pinned Espressif asset not found' }
    $zip = Join-Path $stage $asset
    Invoke-WebRequest -Uri "https://github.com/espressif/esptool/releases/download/v4.9.0/$asset" -OutFile $zip
    $sha = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($matches[0].digest) {
        if ($matches[0].digest -ne "sha256:$sha") { throw 'Espressif asset digest mismatch' }
    } else { Write-Warning 'Upstream asset has no API digest; HTTPS origin and executable version are checked, not a pinned digest.' }
    Expand-Archive -LiteralPath $zip -DestinationPath (Join-Path $stage 'expanded')
    $exe = @(Get-ChildItem (Join-Path $stage 'expanded') -Recurse -File -Filter 'esptool.exe')
    if ($exe.Count -ne 1) { throw 'Expected exactly one esptool.exe' }
    $tools = Join-Path $app 'tools'; New-Item -ItemType Directory -Path $tools | Out-Null
    Copy-Item (Join-Path $exe[0].Directory.FullName '*') -Destination $tools -Recurse
    $version = & (Join-Path $tools 'esptool.exe') version 2>&1 | Out-String
    if ($LASTEXITCODE -ne 0 -or $version -notmatch '\bv?4\.9\.0\b') { throw "esptool version check failed: $version" }
    Write-Host $version
    @("Espressif esptool v4.9.0 official Windows amd64 distribution", "Asset SHA-256: $sha", 'Source: https://github.com/espressif/esptool/tree/v4.9.0', 'Release: https://github.com/espressif/esptool/releases/tag/v4.9.0') | Set-Content (Join-Path $tools 'UPSTREAM.txt')
} finally { Remove-Item -LiteralPath $stage -Recurse -Force }
Copy-Item (Join-Path $PSScriptRoot 'README.md') (Join-Path $app 'README.md')
$archive = Join-Path $Output 'GaggiaFlasher-Windows-x64.zip'
Compress-Archive -Path $app -DestinationPath $archive -CompressionLevel Optimal
$hash = (Get-FileHash $archive -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  GaggiaFlasher-Windows-x64.zip" | Set-Content ($archive + '.sha256') -Encoding ascii
Write-Host "Built: $archive"
