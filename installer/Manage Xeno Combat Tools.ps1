# SPDX-License-Identifier: GPL-3.0-or-later
#requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateSet('MonadoNext','XC1DE')][string]$Recomp,
    [string]$InstallDirectory,
    [string]$PackageDirectory,
    [string]$Profile,
    [string]$LogDirectory,
    [switch]$Rebuild,
    [switch]$Uninstall
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Progress.ps1')
$action = if ($Uninstall) { 'Remove' } else { 'Install / update' }
Write-Host "Xeno Combat Tools - $action"
Write-Host ('-' * 52)
Write-Host 'Close the game before continuing. Saves and other mods are preserved.'
Write-Host ''
$writer = $null
$oldProgress = $env:XENO_INSTALL_PROGRESS
$watch = [Diagnostics.Stopwatch]::new()
$script:xenoPercent = 0
$script:xenoWidth = 0
$script:xenoMessage = ''
$script:xenoAlreadyRemoved = $false
function Show-Stage([int]$percent, [string]$message) {
    $script:xenoPercent = [Math]::Max($script:xenoPercent, $percent)
    $script:xenoMessage = $message
    $elapsed = '{0:00}:{1:00}' -f [Math]::Floor($watch.Elapsed.TotalMinutes), $watch.Elapsed.Seconds
    $line = Format-XenoProgress $script:xenoPercent "[$elapsed] $message"
    if ([Console]::IsOutputRedirected) { Write-Host $line; return }
    $limit = [Math]::Max(40, [Console]::WindowWidth - 1)
    if ($line.Length -gt $limit) { $line = $line.Substring(0, $limit - 3) + '...' }
    Write-Host ("`r" + $line.PadRight([Math]::Max($line.Length, $script:xenoWidth))) -NoNewline -ForegroundColor Cyan
    $script:xenoWidth = $line.Length
}
try {
    if (!$Recomp) {
        Write-Host $(if ($Uninstall) { 'Which game should Xeno Combat Tools be removed from?' } else { 'Which game should receive Xeno Combat Tools?' })
        Write-Host '  1. Monado Next'
        Write-Host '  2. XC1DE NS2 Recomp'
        switch (Read-Host 'Enter 1 or 2') {
            '1' { $Recomp = 'MonadoNext' }
            '2' { $Recomp = 'XC1DE' }
            default { throw 'Choose 1 for Monado Next or 2 for XC1DE NS2 Recomp.' }
        }
    }
    $exeName = if ($Recomp -eq 'XC1DE') { 'xc1de_boot.exe' } else { 'xcde.exe' }
    Write-Host "Select the GAME executable: $exeName."
    if ($Recomp -eq 'MonadoNext') { Write-Host "Monado Next usually stores it in its 'Game files' subfolder, not beside the launcher." }
    if (!$InstallDirectory) {
        Add-Type -AssemblyName System.Windows.Forms
        $dialog = New-Object Windows.Forms.OpenFileDialog
        try {
            $dialog.Title = "$action Xeno Combat Tools - select $exeName"
            $dialog.Filter = "Game executable ($exeName)|$exeName|Executable files (*.exe)|*.exe"
            $dialog.FileName = $exeName
            $dialog.CheckFileExists = $true
            if ($dialog.ShowDialog() -ne [Windows.Forms.DialogResult]::OK) {
                Write-Host "$action cancelled. No files were changed."
                return
            }
            $InstallDirectory = $dialog.FileName
        } finally { $dialog.Dispose() }
    }
    $install = Resolve-XenoGameFolder $InstallDirectory $exeName
    $game = Join-Path $install $exeName
    Write-Host "Game folder: $install"
    if (Get-Process -Name ([IO.Path]::GetFileNameWithoutExtension($exeName)) -ErrorAction SilentlyContinue |
        Where-Object { !$_.Path -or $_.Path -ieq $game }) { throw 'Close the game before continuing.' }
    Write-Host $(if ($Uninstall) { 'Checking for Combat Tools; restoring stock integration if installed.' } else { 'First installation builds the loader. Compatible updates replace only the mod DLL.' })
    Write-Host ''
    $logRoot = if ($LogDirectory) { $LogDirectory } else { Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'Xeno Combat Tools' }
    [IO.Directory]::CreateDirectory($logRoot) > $null
    $log = Join-Path $logRoot $(if ($Uninstall) { 'uninstall.log' } else { 'install.log' })
    $writer = [IO.StreamWriter]::new($log, $false, [Text.UTF8Encoding]::new($false))
    $writer.AutoFlush = $true
    $writer.WriteLine("$action; target=$Recomp; game=$game")
    $env:XENO_INSTALL_PROGRESS = '1'
    $watch.Restart()
    Show-Stage 5 'Checking the selected game'
    $receive = {
        $line = [string]$_
        if ($line -eq '@xeno-heartbeat') {
            Show-Stage $script:xenoPercent $script:xenoMessage
            return
        }
        $writer.WriteLine(('[{0:HH:mm:ss.fff}] {1}' -f [DateTime]::Now, $line))
        if ($line -eq '@xeno-result already-removed') { $script:xenoAlreadyRemoved = $true; return }
        if ($line -match '^@xeno-progress ([0-9]+) (.*)$') { Show-Stage ([int]$Matches[1]) $Matches[2] }
        elseif ($line -match '^@xeno-compile ([0-9]+) ([0-9]+)$') {
            $done = [int]$Matches[1]; $total = [int]$Matches[2]
            Show-Stage (60 + [int](15 * $done / [Math]::Max(1,$total))) "Compiling hooks: $done/$total objects complete"
        }
        elseif ($line -match '^@xeno-detail (.*)$') { Show-Stage $script:xenoPercent $Matches[1] }
        elseif ($line -match '^Native hooks: lifting main with ([0-9]+) declared sites') {
            Show-Stage $script:xenoPercent "Generating $($Matches[1]) game hooks"
        }
        elseif ($line -match '^@progress setup ([0-9]+) ([0-9]+)$') {
            $base = if ($Uninstall) { 20 } else { 40 }
            Show-Stage ($base + [int](40 * [int]$Matches[1] / [Math]::Max(1, [int]$Matches[2]))) 'Preparing the game executable'
        }
    }
    $global:LASTEXITCODE = 0
    function Invoke-XenoProcess([string]$program, [string[]]$arguments) {
        # Windows PowerShell turns redirected native stderr (including ordinary
        # compiler warnings) into error records. Trust the child exit code.
        $priorPreference = $ErrorActionPreference
        try {
            $ErrorActionPreference = 'Continue'
            & $program @arguments 2>&1 | ForEach-Object $receive
            $result = $LASTEXITCODE
        } finally { $ErrorActionPreference = $priorPreference }
        if ($result) { throw "The $Recomp operation failed (exit code $result)." }
    }
    if ($Recomp -eq 'MonadoNext') {
        $backendArgs = @('-NoLogo','-NoProfile','-STA','-ExecutionPolicy','Bypass','-File',
            (Join-Path $PSScriptRoot 'monado-next/Install Monado Combat Tools.ps1'),'-InstallDirectory',$install,'-Interactive')
        if ($Uninstall) { $backendArgs += '-Uninstall' }
        if ($Rebuild) { $backendArgs += '-Rebuild' }
        if ($PackageDirectory) { $backendArgs += @('-PackageDirectory',$PackageDirectory) }
        if ($Profile) { $backendArgs += @('-Profile',$Profile) }
        Invoke-XenoProcess (Join-Path $env:SystemRoot 'System32/WindowsPowerShell/v1.0/powershell.exe') $backendArgs
    } else {
        if ($PackageDirectory -or $Profile) { throw 'XC1DE NS2 Recomp uses the files and settings beside xc1de_boot.exe.' }
        $python = Join-Path $install 'app/tools/python/python.exe'
        if (!(Test-Path -LiteralPath $python -PathType Leaf)) { throw 'Build tools are missing. Complete the normal game setup first.' }
        $buildArgs = @('-u','-B',(Join-Path $PSScriptRoot 'xc1de/deploy.py'),'--install',$install)
        if ($Uninstall) { $buildArgs += '--uninstall' }
        $mutex = [Threading.Mutex]::new($false, 'Local\XenoDpsXc1deInstaller')
        $locked = $false
        try {
            try { $locked = $mutex.WaitOne(0) } catch [Threading.AbandonedMutexException] { $locked = $true }
            if (!$locked) { throw 'Another Combat Tools installation or removal is already running.' }
            Invoke-XenoProcess $python $buildArgs
        } finally {
            if ($locked) { $mutex.ReleaseMutex() }
            $mutex.Dispose()
        }
    }
    $watch.Stop()
    Show-Stage 100 $(if ($script:xenoAlreadyRemoved) { 'Already removed' } elseif ($Uninstall) { 'Removal complete' } else { 'Installation complete' })
    Write-Host "`n"
    Write-Host $(if ($script:xenoAlreadyRemoved) { 'Combat Tools was already removed. No removal was needed.' } elseif ($Uninstall) { 'Combat Tools removed. You can use your usual launcher.' } else { 'Ready. Start the game with your usual launcher.' })
    if (!$Uninstall -and $Recomp -eq 'MonadoNext') { Write-Host 'New profiles start with Quick Arts, DPS and cooldowns enabled. Updates keep saved choices.' }
    Write-Host ('Completed in {0:N1} seconds.' -f $watch.Elapsed.TotalSeconds)
    Write-Host "Details: $log"
} catch {
    if ($writer) { $writer.WriteLine($_.Exception.ToString()); $writer.Dispose(); $writer = $null }
    Write-Host "`n`n$action failed: $($_.Exception.Message)" -ForegroundColor Red
    if ($log -and (Test-Path -LiteralPath $log)) {
        Write-Host 'Recent details:'
        Get-Content -LiteralPath $log -Tail 12 | ForEach-Object { Write-Host "  $_" }
        Write-Host "Full details: $log"
    }
    exit 1
} finally {
    if ($writer) { $writer.Dispose() }
    $env:XENO_INSTALL_PROGRESS = $oldProgress
}
