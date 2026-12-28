# SPDX-License-Identifier: GPL-3.0-or-later
param([Parameter(Mandatory=$true)][string]$Python)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$fixtureParent = Join-Path $projectRoot 'obj/monado-uninstall-checks'
$install = [IO.Path]::GetFullPath((Join-Path $fixtureParent ([Guid]::NewGuid().ToString('N'))))
[IO.Directory]::CreateDirectory((Join-Path $install 'xeno')) > $null
try {
    $game = Join-Path $install 'xcde.exe'
    $runtime = Join-Path $install 'xc2_rt.dll'
    $original = Join-Path $install 'xeno/xcde.original.exe'
    $marker = Join-Path $install 'sites-exe.sha256'
    $dllLive = Join-Path $install 'xeno-combat-tools.dll'
    $pinLive = "$dllLive.sha256"
    [IO.File]::WriteAllText($game, 'loader executable')
    [IO.File]::WriteAllText($runtime, 'untouched runtime')
    [IO.File]::WriteAllText($original, 'stock executable')
    [IO.File]::WriteAllText($dllLive, 'mod DLL')
    [IO.File]::WriteAllText($pinLive, 'mod pin')
    [IO.File]::WriteAllText((Join-Path $install 'xeno/installation.json'), '{}')
    [IO.File]::WriteAllText((Join-Path $install 'xeno.ini'), '[Overlay]')
    function Hash([string]$path) { (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash }
    function Assert-GameClosed {}
    function Install-Executable([string]$source) { throw 'forced stock restoration failure' }
    function Write-AtomicText([string]$path, [string]$text) { [IO.File]::WriteAllText($path, $text) }
    $currentHash = Hash $game; $stockHash = Hash $original; $runtimeHash = Hash $runtime
    $currentMarker = 'loader marker'; $stockMarker = 'stock marker'
    $priorDllHash = Hash $dllLive; $priorPinExists = $true
    $previous = [pscustomobject]@{ Profiles = @() }
    $BuildOnly = $false
    $fileManager = Join-Path $projectRoot 'installer/xeno_files.py'
    $tokens = $null; $errors = $null
    $ast = [Management.Automation.Language.Parser]::ParseFile(
        (Join-Path $projectRoot 'installer/monado-next/Install Monado Combat Tools.ps1'), [ref]$tokens, [ref]$errors)
    if ($errors) { throw $errors }
    $branch = $ast.Find({ param($node)
        $node -is [Management.Automation.Language.IfStatementAst] -and $node.Clauses[0].Item1.Extent.Text -ceq '$Uninstall'
    }, $true)
    if (!$branch) { throw 'Uninstall branch was not found' }
    $body = $branch.Clauses[0].Item2.Extent.Text
    $uninstallCode = [scriptblock]::Create($body.Substring(1, $body.Length - 2))
    try { & $uninstallCode; throw 'Expected restoration failure' }
    catch { if ($_.Exception.Message -ne 'forced stock restoration failure') { throw } }
    if (!(Test-Path -LiteralPath $original) -or !(Test-Path -LiteralPath $dllLive)) {
        throw 'Failed restoration removed recovery files'
    }
    function Install-Executable([string]$source) { Copy-Item -LiteralPath $source -Destination $game -Force }
    & $uninstallCode
    if ((Hash $game) -ne $stockHash -or (Hash $runtime) -ne $runtimeHash) { throw 'Stock restoration failed' }
    foreach ($path in $dllLive, $pinLive, (Join-Path $install 'xeno'), (Join-Path $install 'xeno.ini')) {
        if (Test-Path -LiteralPath $path) { throw "Owned files remain: $path" }
    }
    'PASS: Monado stock restoration precedes cleanup; failures retain backup/DLL; success removes settings and installer state'
} finally {
    if (![IO.Path]::GetFullPath($install).StartsWith([IO.Path]::GetFullPath($fixtureParent) + '\')) {
        throw 'Unexpected fixture cleanup path'
    }
    Remove-Item -LiteralPath $install -Recurse -Force
}
