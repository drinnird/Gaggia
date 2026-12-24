param([string]$Output = (Join-Path $PSScriptRoot 'dist'), [switch]$Portable)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$Output = [System.IO.Path]::GetFullPath($Output)
if (Test-Path $Output) { throw "Output directory already exists: $Output. Choose a new directory." }
$fixture = Join-Path $PSScriptRoot 'fixtures/Gaggia-WP53-Passive-USB-Bench.zip'
& dotnet run --project (Join-Path $PSScriptRoot 'tests/Gaggia.Flasher.Tests.csproj') -c Release -- $fixture
if ($LASTEXITCODE -ne 0) { throw 'Validation tests failed' }
$app = Join-Path $Output 'GaggiaFlasher'
$selfContained = if ($Portable) { 'true' } else { 'false' }
$mode = if ($Portable) { 'portable-self-contained' } else { 'compact-framework-dependent' }
& dotnet publish (Join-Path $PSScriptRoot 'src/Gaggia.Flasher.csproj') -c Release -r win-x64 --self-contained $selfContained -o $app
if ($LASTEXITCODE -ne 0) { throw 'Windows publish failed' }
if (!(Test-Path (Join-Path $app 'GaggiaFlasher.exe'))) { throw 'Expected executable missing' }
# The app uses neutral English resources. Do not remove arbitrary DLLs or trim WinForms.
$nonEnglish = @(Get-ChildItem $app -Recurse -File -Filter '*.resources.dll' | Where-Object { $_.Directory.Name -notin @('en', 'en-US') })
$nonEnglish | Remove-Item -Force
Get-ChildItem $app -Recurse -File -Filter '*.pdb' | Remove-Item -Force
if (!$Portable -and (Test-Path (Join-Path $app 'coreclr.dll'))) { throw 'Compact publish unexpectedly contains the .NET runtime' }
if ($Portable -and !(Test-Path (Join-Path $app 'coreclr.dll'))) { throw 'Portable publish is missing its .NET runtime' }
$runtimeAssetName = $null
$runtimeVersion = $null
$launcherBytes = 0
if (!$Portable) {
    # Publish the official installer separately, never inside the compact ZIP.
    $config = Get-Content (Join-Path $app 'GaggiaFlasher.runtimeconfig.json') -Raw | ConvertFrom-Json
    $frameworks = @($config.runtimeOptions.frameworks) + @($config.runtimeOptions.framework)
    $required = @($frameworks | Where-Object { $_ -and $_.name -in @('Microsoft.NETCore.App','Microsoft.WindowsDesktop.App') } | ForEach-Object { [version]$_.version } | Sort-Object -Descending)
    if (!$required.Count -or $required[0].Major -ne 10) { throw 'Unexpected runtime configuration' }
    $minimumVersion = $required[0].ToString()
    $metadata = Invoke-RestMethod -Uri 'https://builds.dotnet.microsoft.com/dotnet/release-metadata/10.0/releases.json'
    $release = @($metadata.releases | Where-Object { $_.'release-version' -eq $metadata.'latest-release' })
    if ($release.Count -ne 1) { throw 'Cannot identify the latest Microsoft .NET 10 release' }
    $desktop = $release[0].windowsdesktop
    $runtimeVersion = [string]$desktop.version
    if ($runtimeVersion -notmatch '^10\.0\.\d+$' -or [version]$runtimeVersion -lt $required[0]) { throw 'Incompatible Desktop Runtime release' }
    $file = @($desktop.files | Where-Object { $_.rid -eq 'win-x64' -and $_.name -eq 'windowsdesktop-runtime-win-x64.exe' })
    if ($file.Count -ne 1 -or $file[0].hash -notmatch '^[a-fA-F0-9]{128}$') { throw 'Microsoft installer metadata missing' }
    $runtimeAssetName = "windowsdesktop-runtime-$runtimeVersion-win-x64.exe"
    $upstream = [string]$file[0].url
    if ($upstream -ne "https://builds.dotnet.microsoft.com/dotnet/WindowsDesktop/$runtimeVersion/$runtimeAssetName") { throw 'Unexpected Microsoft download location' }
    $installer = Join-Path $Output $runtimeAssetName
    Invoke-WebRequest -Uri $upstream -OutFile $installer
    $runtimeHash = (Get-FileHash $installer -Algorithm SHA512).Hash.ToLowerInvariant()
    if ($runtimeHash -ne $file[0].hash.ToLowerInvariant()) { throw 'Microsoft runtime installer SHA-512 mismatch' }
    $url = $upstream
    if ($env:GITHUB_ACTIONS -eq 'true') {
        if ($env:GITHUB_SERVER_URL -ne 'https://github.com' -or $env:GITHUB_REPOSITORY -notmatch '^[a-zA-Z0-9_.-]+/[a-zA-Z0-9_.-]+$' -or $env:GITHUB_RUN_ID -notmatch '^\d+$' -or $env:GITHUB_RUN_ATTEMPT -notmatch '^\d+$') { throw 'Missing GitHub release coordinates' }
        $tag = "gaggia-flasher-v1-$env:GITHUB_RUN_ID-$env:GITHUB_RUN_ATTEMPT"
        $url = "$env:GITHUB_SERVER_URL/$env:GITHUB_REPOSITORY/releases/download/$tag/$runtimeAssetName"
    }
    $generated = Join-Path $Output 'RuntimeAsset.g.cs'
    @"
internal static class RuntimeAsset {
    internal const string MinimumVersion = "$minimumVersion";
    internal const string Version = "$runtimeVersion";
    internal const string Url = "$url";
    internal const string Sha512 = "$runtimeHash";
}
"@ | Set-Content $generated -Encoding ascii
    # The Framework compiler is shipped with Windows; the entry point needs no .NET 10.
    $csc = Join-Path $env:WINDIR 'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
    if (!(Test-Path $csc)) { throw 'Windows .NET Framework compiler missing' }
    Rename-Item (Join-Path $app 'GaggiaFlasher.exe') 'GaggiaFlasher.App.exe'
    $launcher = Join-Path $app 'GaggiaFlasher.exe'
    & $csc /nologo /target:winexe /platform:x64 /optimize+ /reference:System.Windows.Forms.dll /reference:System.Drawing.dll "/out:$launcher" (Join-Path $PSScriptRoot 'launcher/Launcher.cs') $generated
    if ($LASTEXITCODE -ne 0 -or !(Test-Path $launcher)) { throw 'Runtime launcher compilation failed' }
    foreach ($check in @('--self-test','--check-runtime','--launcher-smoke-test')) {
        $result = Start-Process -FilePath $launcher -ArgumentList $check -Wait -PassThru
        if ($result.ExitCode -ne 0) { throw "Runtime launcher $check failed: $($result.ExitCode)" }
    }
    $launcherBytes = (Get-Item $launcher).Length
    Remove-Item $generated -Force
}
$appBytes = [long](Get-ChildItem $app -Recurse -File | Measure-Object Length -Sum).Sum
$stage = Join-Path ([System.IO.Path]::GetTempPath()) ('gaggia-esptool-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stage | Out-Null
try {
    $asset = 'esptool-v4.9.0-windows-amd64.zip'
    # Authenticate only the GitHub REST request; never forward the token to asset downloads.
    $apiHeaders = @{'User-Agent'='GaggiaFlasher-build/1.0'; 'Accept'='application/vnd.github+json'; 'X-GitHub-Api-Version'='2022-11-28'}
    if ($env:GITHUB_TOKEN) {
        $apiHeaders['Authorization'] = "Bearer $($env:GITHUB_TOKEN)"
    } elseif ($env:GITHUB_ACTIONS -eq 'true') {
        throw 'GITHUB_TOKEN is missing from the build step. Use the updated GitHub Actions workflow.'
    }
    $api = Invoke-RestMethod -Uri 'https://api.github.com/repos/espressif/esptool/releases/tags/v4.9.0' -Headers $apiHeaders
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
    # Keep esptool and shared runtime/support files, but not unused standalone tools.
    # These executables are not called by the flasher. Keep licenses and notices.
    $unusedTools = @(Get-ChildItem $tools -Recurse -File | Where-Object { $_.Name -in @('espefuse.exe','espsecure.exe','esp_rfc2217_server.exe','esp_rfc2217.exe') })
    $unusedToolBytes = [long](($unusedTools | Measure-Object Length -Sum).Sum)
    $unusedTools | Remove-Item -Force
    $version = & (Join-Path $tools 'esptool.exe') version 2>&1 | Out-String
    if ($LASTEXITCODE -ne 0 -or $version -notmatch '\bv?4\.9\.0\b') { throw "esptool version check failed: $version" }
    Write-Host $version
    # Exercise the actual shipped tool with no USB hardware attached.
    foreach ($command in @('flash_id','read_flash','write_flash','erase_flash')) {
        $help = & (Join-Path $tools 'esptool.exe') $command --help 2>&1 | Out-String
        if ($LASTEXITCODE -ne 0 -or $help -notmatch [regex]::Escape($command)) { throw "Bundled esptool command check failed: $command" }
    }
    @("Espressif esptool v4.9.0 official Windows amd64 distribution", "Asset SHA-256: $sha", 'Source: https://github.com/espressif/esptool/tree/v4.9.0', 'Release: https://github.com/espressif/esptool/releases/tag/v4.9.0') | Set-Content (Join-Path $tools 'UPSTREAM.txt')
} finally { Remove-Item -LiteralPath $stage -Recurse -Force }
Copy-Item (Join-Path $PSScriptRoot 'README.md') (Join-Path $app 'README.md')
$toolBytes = [long](Get-ChildItem (Join-Path $app 'tools') -Recurse -File | Measure-Object Length -Sum).Sum
$info = [ordered]@{
    version = '1.0.0'
    mode = $mode
    required_desktop_runtime = $(if ($Portable) { 'bundled' } else { '.NET 10 Desktop Runtime x64' })
    runtime_installer_asset = $runtimeAssetName
    runtime_installer_version = $runtimeVersion
    launcher_bytes = $launcherBytes
    app_publish_bytes = $appBytes
    esptool_bundle_bytes = $toolBytes
    unused_esptool_executable_bytes_removed = $unusedToolBytes
    non_english_satellites_removed = $nonEnglish.Count
}
$info | ConvertTo-Json | Set-Content (Join-Path $app 'build-info.json') -Encoding utf8
$archive = Join-Path $Output 'GaggiaFlasher-Windows-x64.zip' 
Compress-Archive -Path $app -DestinationPath $archive -CompressionLevel Optimal
$hash = (Get-FileHash $archive -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  GaggiaFlasher-Windows-x64.zip" | Set-Content ($archive + '.sha256') -Encoding ascii
$info['distribution_bytes'] = [long](Get-ChildItem $app -Recurse -File | Measure-Object Length -Sum).Sum
$info['zip_bytes'] = (Get-Item $archive).Length
$info['zip_sha256'] = $hash
$info | ConvertTo-Json | Set-Content (Join-Path $Output 'size-report.json') -Encoding utf8
$info | ConvertTo-Json | Write-Host
if ($env:GITHUB_STEP_SUMMARY) {
    @("## Flasher build size", "Mode: $mode", "", "| Component | Bytes |", "| --- | ---: |", "| Published app | $appBytes |", "| Bundled esptool | $toolBytes |", "| Unused tool executables removed | $unusedToolBytes |", "| Distribution | $($info['distribution_bytes']) |", "| Download ZIP | $($info['zip_bytes']) |") | Add-Content $env:GITHUB_STEP_SUMMARY -Encoding utf8
}
Write-Host "Built: $archive"
