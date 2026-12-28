# SPDX-License-Identifier: GPL-3.0-or-later
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $root 'installer/Progress.ps1')
if ((Format-XenoProgress 50 'Testing') -ne '[==========          ]  50%  Testing') { throw 'Progress formatting failed' }
$fixture = Join-Path $root ('obj/installer-ui/' + [Guid]::NewGuid().ToString('N'))
$installer = Join-Path $fixture 'installer'
$game = Join-Path $fixture 'Launcher/Game files'
[IO.Directory]::CreateDirectory((Join-Path $installer 'monado-next')) > $null
[IO.Directory]::CreateDirectory($game) > $null
try {
    Copy-Item -LiteralPath (Join-Path $root 'installer/Progress.ps1') -Destination $installer
    Copy-Item -LiteralPath (Join-Path $root 'installer/Manage Xeno Combat Tools.ps1') -Destination $installer
    [IO.File]::WriteAllText((Join-Path $game 'xcde.exe'), 'fixture, never executed')
    if ((Resolve-XenoGameFolder (Split-Path -Parent $game) 'xcde.exe') -ne $game) { throw 'Launcher folder resolution failed' }
    if ((Resolve-XenoGameFolder (Join-Path $game 'xcde.exe') 'xcde.exe') -ne $game) { throw 'EXE selection failed' }
    $backend = Join-Path $installer 'monado-next/Install Monado Combat Tools.ps1'
    @'
param($InstallDirectory, $Profile, [switch]$Interactive, [switch]$Uninstall, [switch]$Rebuild)
. (Join-Path (Split-Path -Parent $PSScriptRoot) 'Progress.ps1')
if ($Profile -eq 'AlreadyRemoved') { Write-Output '@xeno-result already-removed'; return }
Write-XenoStage 30 'Fixture build'
Write-Output 'Compiler details only in log'
& cmd.exe /c 'echo Native compiler warning 1>&2'
Write-Output '@xeno-compile 3 12'
Start-Sleep -Milliseconds 1100
Write-Output '@xeno-heartbeat'
Write-Output '@xeno-compile 12 12'
Write-Output '@xeno-detail Linking game executable'
Write-XenoStage 70 'Fixture apply'
if ($Rebuild) { throw 'Expected fixture failure' }
'@ | Set-Content -LiteralPath $backend -Encoding UTF8
    $manager = Join-Path $installer 'Manage Xeno Combat Tools.ps1'
    $logs = Join-Path $fixture 'logs'
    foreach ($mode in 'install','remove','fail','already-removed') {
        $arguments = @('-NoProfile','-ExecutionPolicy','Bypass','-File',$manager,'-Recomp','MonadoNext',
            '-InstallDirectory',(Join-Path $game 'xcde.exe'),'-LogDirectory',$logs)
        if ($mode -eq 'remove') { $arguments += '-Uninstall' }
        if ($mode -eq 'fail') { $arguments += '-Rebuild' }
        if ($mode -eq 'already-removed') { $arguments += @('-Uninstall','-Profile','AlreadyRemoved') }
        $output = & powershell.exe @arguments 2>&1 | Out-String
        $code = $LASTEXITCODE
        if ($mode -eq 'already-removed') {
            if ($code -or $output -notmatch 'Already removed' -or $output -notmatch 'No removal was needed' -or $output -match 'Removal complete') {
                throw "Already-removed result is misleading: $output"
            }
            continue
        }
        if ($output -notmatch '3/12 objects complete' -or $output -notmatch '\[00:0[1-9]\]' -or $output -notmatch 'Linking game executable') {
            throw "Live elapsed time or object counts missing: $output"
        }
        if ($mode -eq 'fail') {
            if ($code -ne 1 -or $output -notmatch 'Expected fixture failure' -or $output -match '100%') { throw "Failure UI incorrect: $output" }
        } else {
            if ($code -or $output -notmatch '100%' -or $output -match 'Compiler details') { throw "Success UI incorrect: $output" }
            if ($mode -eq 'remove' -and $output -notmatch 'Removal complete') { throw 'Remove caption missing' }
        }
        $log = Join-Path $logs $(if ($mode -eq 'remove') { 'uninstall.log' } else { 'install.log' })
        if ((Get-Content -LiteralPath $log -Raw) -notmatch 'Compiler details') { throw 'Build log missing' }
    }
    Write-Output 'PASS: EXE selection, live elapsed time, compile counts, install/removal captions, logs and failure exit status'
} finally {
    # This fresh GUID fixture is the only tree removed.
    Remove-Item -LiteralPath $fixture -Recurse -Force
}
