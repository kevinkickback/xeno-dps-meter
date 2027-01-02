# SPDX-License-Identifier: GPL-3.0-or-later
param([Parameter(Mandatory=$true)][string]$Python)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
. (Join-Path $projectRoot 'installer/Progress.ps1')
$fixtureParent = Join-Path $projectRoot 'obj/monado-uninstall-checks'
$install = [IO.Path]::GetFullPath((Join-Path $fixtureParent ([Guid]::NewGuid().ToString('N'))))
[IO.Directory]::CreateDirectory((Join-Path $install 'xeno')) > $null
try {
    $game = Join-Path $install 'xcde.exe'
    $runtime = Join-Path $install 'xc2_rt.dll'
    $original = Join-Path $install 'xeno/xcde.original.exe'
    $originalMarker = Join-Path $install 'xeno/sites-exe.original.sha256'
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
    $previous = [pscustomobject]@{ Profiles = @('Test') }
    $packageName = 'Xeno Combat Tools'; $legacyName = 'Party DPS'; $supersededCheatHashes = @()
    $cheat = Join-Path $projectRoot 'installer/monado-next/BB7B2F62784F5FAA.txt'
    $activePackage = Join-Path $install 'monado-data/profiles/Test/mods/Xeno Combat Tools'
    $archivedPackage = Join-Path $install 'monado-data/removed-mods/2026-01-01_12-00-00_123_Xeno Combat Tools'
    foreach ($folder in $activePackage, $archivedPackage) {
        [IO.Directory]::CreateDirectory((Join-Path $folder 'cheats')) > $null
        Copy-Item -LiteralPath $cheat -Destination (Join-Path $folder 'cheats/BB7B2F62784F5FAA.txt')
    }
    $selection = Join-Path $install 'monado-data/profiles/Test/mods/.cheats_enabled.tsv'
    [IO.File]::WriteAllText($selection, "Xeno Combat Tools`tQuick Arts`r`nOther Mod`tKeep`r`n")
    $BuildOnly = $false
    $fileManager = Join-Path $projectRoot 'installer/xeno_files.py'
    $tokens = $null; $errors = $null
    $ast = [Management.Automation.Language.Parser]::ParseFile(
        (Join-Path $projectRoot 'installer/monado-next/Install Monado Combat Tools.ps1'), [ref]$tokens, [ref]$errors)
    if ($errors) { throw $errors }
    # Exercise the production contract decision for older loaders without
    # invoking compilation or touching an actual installation.
    $loaderDecision = $ast.Find({ param($node)
        $node -is [Management.Automation.Language.AssignmentStatementAst] -and $node.Left.Extent.Text -ceq '$needsLoader'
    }, $true)
    $dllOnlyGuard = $ast.Find({ param($node)
        $node -is [Management.Automation.Language.IfStatementAst] -and $node.Clauses[0].Item1.Extent.Text -ceq '$UpdateModOnly -and $needsLoader'
    }, $true)
    if (!$loaderDecision -or !$dllOnlyGuard) { throw 'Loader upgrade decision/guard was not found' }
    $savedPrevious = $previous
    $loaderFingerprint = 'current-47-site-contract'
    foreach ($oldContract in 'prior-34-site-contract', 'prior-41-site-contract', $null) {
        $previous = [pscustomobject]@{ LoaderFingerprint = $oldContract }
        . ([scriptblock]::Create($loaderDecision.Extent.Text))
        if (!$needsLoader) { throw 'An older contract did not require a loader rebuild' }
        $UpdateModOnly = $true
        try { . ([scriptblock]::Create($dllOnlyGuard.Extent.Text)); throw 'Older loader accepted DLL-only update' }
        catch { if ($_.Exception.Message -notmatch 'loader upgrade') { throw } }
    }
    $previous = [pscustomobject]@{ LoaderFingerprint = $loaderFingerprint }
    . ([scriptblock]::Create($loaderDecision.Extent.Text))
    if ($needsLoader) { throw 'Compatible contract unnecessarily requested a rebuild' }
    $previous = $savedPrevious; $UpdateModOnly = $false
    foreach ($name in 'Read-Cheat', 'Test-CurrentCheat', 'Test-PreviousCheat', 'Remove-OwnedCombatPackage', 'Assert-CombatToolsAbsent') {
        $definition = $ast.Find({ param($node)
            $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq $name
        }, $true)
        . ([scriptblock]::Create($definition.Extent.Text))
    }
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
    $preserved = @{}
    foreach ($name in 'xeno/diagnostics/hp-previous.jsonl', 'xeno/history/battle-previous.json', 'xeno/exports/previous.csv') {
        $path = Join-Path $install $name
        [IO.Directory]::CreateDirectory((Split-Path -Parent $path)) > $null
        [IO.File]::WriteAllText($path, "preserve $name")
        $preserved[$path] = Hash $path
    }
    & $uninstallCode
    if ((Hash $game) -ne $stockHash -or (Hash $runtime) -ne $runtimeHash) { throw 'Stock restoration failed' }
    foreach ($path in $dllLive, $pinLive, (Join-Path $install 'xeno/installation.json'), (Join-Path $install 'xeno.ini'), $original) {
        if (Test-Path -LiteralPath $path) { throw "Owned files remain: $path" }
    }
    foreach ($path in $preserved.Keys) { if ((Hash $path) -ne $preserved[$path]) { throw 'Uninstall changed diagnostic/history/export data' } }
    if ((Test-Path -LiteralPath $activePackage) -or (Test-Path -LiteralPath $archivedPackage)) {
        throw 'Active/archived combat package remained'
    }
    if ([IO.File]::ReadAllText($selection) -cne "Other Mod`tKeep`r`n") { throw 'Foreign selection changed' }
    $previous = $null
    $result = & $uninstallCode
    if ($result -notcontains '@xeno-result already-removed') { throw 'Clean removal did not report already removed' }
    foreach ($orphan in 'backup','profile','loader') {
        if ($orphan -eq 'backup') {
            [IO.Directory]::CreateDirectory((Split-Path -Parent $original)) > $null
            [IO.File]::WriteAllText($original, 'recovery data')
        } elseif ($orphan -eq 'profile') {
            [IO.Directory]::CreateDirectory($activePackage) > $null
        } else {
            [IO.File]::WriteAllText($game, 'orphaned loader: XenoCombatQueryV1')
        }
        try { & $uninstallCode; throw 'Orphaned mod was reported as removed' }
        catch { if ($_.Exception.Message -notmatch 'installation record is missing') { throw } }
        if ($orphan -eq 'backup') {
            if (!(Test-Path -LiteralPath $original)) { throw 'Recovery backup was deleted' }
            Remove-Item -LiteralPath $original
        } elseif ($orphan -eq 'profile') {
            if (!(Test-Path -LiteralPath $activePackage)) { throw 'Orphaned package was deleted' }
            [IO.Directory]::Delete($activePackage)
        } else {
            if ([IO.File]::ReadAllText($game) -notmatch 'XenoCombatQueryV1') { throw 'Orphaned loader was changed' }
        }
    }
    'PASS: older/missing loader contracts require rebuilds and reject DLL-only updates; Monado stock restoration precedes cleanup and preserves diagnostic/history/export data'
} finally {
    if (![IO.Path]::GetFullPath($install).StartsWith([IO.Path]::GetFullPath($fixtureParent) + '\')) {
        throw 'Unexpected fixture cleanup path'
    }
    Remove-Item -LiteralPath $install -Recurse -Force
}
