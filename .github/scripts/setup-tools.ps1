# SPDX-License-Identifier: GPL-3.0-or-later
#requires -Version 5.1
$ErrorActionPreference = 'Stop'
function Expand-PinnedTool([string]$Url, [string]$Checksum, [string]$Name) {
    $archive = Join-Path $env:RUNNER_TEMP "$Name.zip"
    $directory = Join-Path $env:RUNNER_TEMP $Name
    Write-Host "Downloading $Name"
    & curl.exe --fail --location --retry 2 --connect-timeout 20 --max-time 120 --output $archive $Url
    if ($LASTEXITCODE) { throw "$Name download failed" }
    if ((Get-FileHash $archive -Algorithm SHA256).Hash.ToLowerInvariant() -ne $Checksum) { throw "$Name checksum mismatch" }
    Write-Host "Extracting verified $Name archive"
    $null = New-Item -ItemType Directory -Path $directory
    & tar.exe -xf $archive -C $directory
    if ($LASTEXITCODE) { throw "$Name extraction failed" }
    return $directory
}
$zig = Expand-PinnedTool 'https://ziglang.org/download/0.17.1/zig-x86_64-windows-0.17.1.zip' 'b03f477a1943673e02aca0f570e8030dffd536ce1f45cbc4d3326ec31159562e' 'zig'
$actionlint = Expand-PinnedTool 'https://github.com/rhysd/actionlint/releases/download/v1.7.12/actionlint_1.7.12_windows_amd64.zip' '6e7241b51e6817ea6a047693d8e6fed13b31819c9a0dd6c5a726e1592d22f6e9' 'actionlint'
"ZIG_EXE=$zig/zig-x86_64-windows-0.17.1/zig.exe" >> $env:GITHUB_ENV
"ACTIONLINT_EXE=$actionlint/actionlint.exe" >> $env:GITHUB_ENV
python -m pip install --disable-pip-version-check --requirement .github/requirements-lint.txt
if ($LASTEXITCODE) { throw 'Lint tool installation failed.' }
