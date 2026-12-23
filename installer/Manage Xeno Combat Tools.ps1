# SPDX-License-Identifier: GPL-3.0-or-later
#requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateSet('MonadoNext','XC1DE')][string]$Recomp,
    [string]$InstallDirectory,
    [string]$PackageDirectory,
    [string]$Profile,
    [switch]$Rebuild,
    [switch]$Uninstall
)

$ErrorActionPreference = 'Stop'

if (!$Recomp) {
    Write-Host 'Which recomp do you want to use?'
    Write-Host '  1. Monado Next'
    Write-Host '  2. XC1DE NS2 Recomp'
    switch (Read-Host 'Enter 1 or 2') {
        '1' { $Recomp = 'MonadoNext' }
        '2' { $Recomp = 'XC1DE' }
        default { throw 'Choose 1 for Monado Next or 2 for XC1DE NS2 Recomp.' }
    }
}

$exeName = if ($Recomp -eq 'XC1DE') { 'xc1de_boot.exe' } else { 'xcde.exe' }
if (!$InstallDirectory) {
    Add-Type -AssemblyName System.Windows.Forms
    $dialog = New-Object Windows.Forms.FolderBrowserDialog
    try {
        $dialog.Description = "Select the game folder containing $exeName. The folder name can be anything."
        $dialog.ShowNewFolderButton = $false
        if ($dialog.ShowDialog() -ne [Windows.Forms.DialogResult]::OK) { return }
        $InstallDirectory = $dialog.SelectedPath
    } finally { $dialog.Dispose() }
}
$install = (Resolve-Path -LiteralPath $InstallDirectory).ProviderPath
$game = Join-Path $install $exeName
if (!(Test-Path -LiteralPath $game -PathType Leaf)) { throw "The selected folder does not contain $exeName." }
if (Get-Process -Name ([IO.Path]::GetFileNameWithoutExtension($exeName)) -ErrorAction SilentlyContinue |
    Where-Object { !$_.Path -or $_.Path -ieq $game }) {
    throw 'Close the game before installing or uninstalling the meter.'
}

if ($Recomp -eq 'MonadoNext') {
    $params = @{ InstallDirectory = $install; Interactive = $true; Uninstall = $Uninstall; Rebuild = $Rebuild }
    if ($PackageDirectory) { $params.PackageDirectory = $PackageDirectory }
    if ($Profile) { $params.Profile = $Profile }
    & (Join-Path $PSScriptRoot 'monado-next/Install Monado Combat Tools.ps1') @params
} else {
    if ($PackageDirectory -or $Profile) { throw 'XC1DE NS2 Recomp uses the files and settings in its game folder.' }
    $python = Join-Path $install 'app/tools/python/python.exe'
    if (!(Test-Path -LiteralPath $python -PathType Leaf)) {
        throw 'The XC1DE build tools are missing. Finish the normal launcher setup first.'
    }
    $buildArgs = @('-u','-B',(Join-Path $PSScriptRoot 'xc1de/deploy.py'),'--install',$install)
    if ($Uninstall) { $buildArgs += '--uninstall' }
    $mutex = [Threading.Mutex]::new($false, 'Local\XenoDpsXc1deInstaller')
    $locked = $false
    try {
        try { $locked = $mutex.WaitOne(0) }
        catch [Threading.AbandonedMutexException] { $locked = $true }
        if (!$locked) { throw 'Another XC1DE meter installation or removal is already in progress.' }
        & $python @buildArgs
        if ($LASTEXITCODE) { throw 'The XC1DE meter could not be installed or removed. See the build output above.' }
    } finally {
        if ($locked) { $mutex.ReleaseMutex() }
        $mutex.Dispose()
    }
}
