# Signs a release's Windows zip with your update key, so that installed copies of swapdeck will take it.
# Run it on your own computer once GitHub has added the zip to the release. The key never leaves it.
#
#   .\win\sign-release.ps1 v0.15.0 -Key $HOME\.swapdeck\update.key -Swapdeck .\swapdeck.exe
param(
    [Parameter(Mandatory)][string]$Tag,
    [Parameter(Mandatory)][string]$Key,
    [Parameter(Mandatory)][string]$Swapdeck
)
$ErrorActionPreference = 'Stop'
$zip = "swapdeck-$($Tag.TrimStart('v'))-windows-x64.zip"
$work = Join-Path $env:TEMP "swapdeck-sign-$Tag"
New-Item -ItemType Directory -Force $work | Out-Null
gh release download $Tag --repo killerapp/swapdeck --pattern $zip --dir $work --clobber
if ($LASTEXITCODE) { throw "Couldn't download $zip from $Tag" }
& (Resolve-Path $Swapdeck).Path key sign $Key (Join-Path $work $zip)
if ($LASTEXITCODE) { throw "Couldn't sign $zip" }
gh release upload $Tag (Join-Path $work "$zip.sig") --repo killerapp/swapdeck --clobber
if ($LASTEXITCODE) { throw "Couldn't add the signature to $Tag" }
"Added $zip.sig to $Tag"
