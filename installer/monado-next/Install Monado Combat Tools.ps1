# SPDX-License-Identifier: GPL-3.0-or-later
#requires -Version 5.1
[CmdletBinding()]
param(
    [string]$InstallDirectory,
    [string]$PackageDirectory,
    [string]$Profile,
    [switch]$Interactive,
    [switch]$BuildOnly,
    [switch]$Rebuild,
    [switch]$UpdateModOnly,
    [switch]$Uninstall
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '../Progress.ps1')
$projectRoot = (Get-Item -LiteralPath $PSScriptRoot).Parent.Parent.FullName
$versionFile = Join-Path $projectRoot 'VERSION'
if (!(Test-Path -LiteralPath $versionFile)) { $versionFile = Join-Path $projectRoot 'installer/VERSION' }
$release = [IO.File]::ReadAllText($versionFile).Trim()
$payloadRevision = 11
$launcherSettings = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'Monado Next/launcher.json'
if (Test-Path -LiteralPath $launcherSettings -PathType Leaf) {
    $launcherSettings = Get-Content -LiteralPath $launcherSettings -Raw | ConvertFrom-Json
}
function Select-Folder([string]$description) {
    Add-Type -AssemblyName System.Windows.Forms
    $dialog = New-Object Windows.Forms.FolderBrowserDialog
    try {
        $dialog.Description = $description
        $dialog.ShowNewFolderButton = $false
        if ($dialog.ShowDialog() -ne [Windows.Forms.DialogResult]::OK) { throw 'Folder selection cancelled.' }
        $dialog.SelectedPath
    } finally { $dialog.Dispose() }
}

if (!$InstallDirectory) {
    $InstallDirectory = $launcherSettings.Install
    if ($Interactive -and (!$InstallDirectory -or !(Test-Path -LiteralPath (Join-Path $InstallDirectory 'xcde.exe') -PathType Leaf))) {
        $InstallDirectory = Select-Folder 'Select the existing Monado Next game folder containing xcde.exe.'
    }
}
if (!$InstallDirectory) { throw 'Pass -InstallDirectory with the existing Monado Next game folder.' }
$install = (Resolve-Path -LiteralPath $InstallDirectory).ProviderPath
if (!$PackageDirectory) {
    for ($folder = Get-Item -LiteralPath $install; $folder; $folder = $folder.Parent) {
        if ((Test-Path -LiteralPath (Join-Path $folder.FullName 'tools/local_data.py') -PathType Leaf) -and
            (Test-Path -LiteralPath (Join-Path $folder.FullName 'VERSION') -PathType Leaf)) {
            $PackageDirectory = $folder.FullName
            break
        }
    }
    if (!$PackageDirectory -and $Interactive) {
        $PackageDirectory = Select-Folder 'Select the Monado Next 0.1.7 launcher folder containing VERSION and tools.'
    }
}
if (!$PackageDirectory) { throw 'Pass -PackageDirectory with the Monado Next 0.1.7 launcher folder.' }
$package = (Resolve-Path -LiteralPath $PackageDirectory).ProviderPath
if (!$Profile) { $Profile = $launcherSettings.Profile }
if (!$Profile -or $Profile -ieq 'Vanilla') { $Profile = 'DPS Meter' }
if ($Profile -notmatch '^[A-Za-z0-9][A-Za-z0-9 _.-]{0,63}$' -or $Profile -match '[ .]$') {
    throw 'Choose a valid Monado Next profile name.'
}

$game = Join-Path $install 'xcde.exe'
$runtime = Join-Path $install 'xc2_rt.dll'
$marker = Join-Path $install 'monado-data/sites-exe.sha256'
$state = Join-Path $install 'xeno'
$manifest = Join-Path $state 'installation.json'
if (Test-Path -LiteralPath (Join-Path $install 'cheats/native-tools.json') -PathType Leaf) {
    throw 'An external native-tools manager owns this game executable. Use that manager to update or remove Combat Tools so other modules are preserved.'
}
$original = Join-Path $state 'xcde.original.exe'
$originalMarker = Join-Path $state 'sites-exe.original.sha256'
$cheat = Join-Path $PSScriptRoot 'BB7B2F62784F5FAA.txt'
$packageName = 'Xeno Combat Tools'
$legacyName = 'Party DPS'
$supersededCheatHashes = @(
    '444B09A792D1B0F8E7DDF15C6239B68A8D1189B5CCB8834BE0E8C7141C7BE3B4',
    '561AFAA73D2C1AE8BAB586F5D3A711BDF496BAB65BD9824E5611F0A28BAE5EDC',
    '055A3167A146DA33957C44346D1BF2F0E458971BAB7D13ECA22E5451DD814811',
    'A41DC7CD6840E101544306B5FC3C7A343F5EA21B2C3B454797DC4D97259F7F55',
    'C7D09389174C1E613B3640EA0F3A6EAC8EAFBF371393FE479B7371E5D2748351',
    '2CACCC2F09E33B0DBA8C7E3CE564671AD4B19850513D078124A5BA992D9E85C2',
    '56B11E3940E00BA04AF5184A43EF7B9FC7595ADF0BB07D0F2941FDD7DFBABAB6'
)
$baseline = $env:MONADO_NEXT_BASELINE_DIR
if (!$baseline) { $baseline = Join-Path $package '.local/xcde-baseline' }
$python = Join-Path $baseline 'tools/python/python.exe'
$siteHash = 'D07A1AF405C3CED49C141166094350675053607AB0FDD5201C15E75358F29F10'
$supportedRuntimeHash = 'DDF3ED4CCF6113666E79F009B2686B98D1F5A81162F1EB8BB80A565AAC3D7D21'

function Hash([string]$path) {
    (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
}

function Assert-CombatToolsAbsent {
    foreach ($path in $dllLive, $pinLive, $original, $originalMarker) {
        if (Test-Path -LiteralPath $path) {
            throw 'The installation record is missing but Combat Tools files remain. Recovery files have been preserved.'
        }
    }
    $profiles = Join-Path $install 'monado-data/profiles'
    if (Test-Path -LiteralPath $profiles -PathType Container) {
        foreach ($profileFolder in Get-ChildItem -LiteralPath $profiles -Directory) {
            foreach ($name in $packageName, $legacyName) {
                if (Test-Path -LiteralPath (Join-Path $profileFolder.FullName "mods/$name")) {
                    throw 'The installation record is missing but a Combat Tools profile package remains. No files were removed.'
                }
            }
        }
    }
    # A stripped loader still needs its exported DLL query name. Do not label
    # an orphaned loader executable as a clean, already-removed installation.
    if ([Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($game)).Contains('XenoCombatQueryV1')) {
        throw 'The installation record is missing but the executable still contains the Combat Tools loader. Repair the game through Monado Next.'
    }
}

function Read-Cheat([string]$path) {
    [IO.File]::ReadAllText($path).Replace("`r`n", "`n")
}

function Test-CurrentCheat([string]$path) {
    (Read-Cheat $path) -ceq (Read-Cheat $cheat)
}

function Test-PreviousCheat([string]$path) {
    $currentCheat = Read-Cheat $cheat
    $oldLabels = $currentCheat.Replace('[DPS Meter]', '[Show DPS Meter]').Replace('[Combo Arts Cooldowns]', '[Show Combo Arts Cooldowns]')
    $previousCheat = $oldLabels.Replace("`n[Quick Arts]`n40000000 00000000 00000000`n", '')
    $previousLabel = $previousCheat.Replace('[Show Combo Arts Cooldowns]', '[Show AI Art Cooldown]')
    (Read-Cheat $path) -cin @($oldLabels, $previousCheat, $previousLabel)
}

function Convert-CombatSelections([string]$text, [bool]$migrate) {
    $updated = $text -creplace '(?m)^Xeno Combat Tools\tShow AI Art Cooldown(?=\r?$)', "$packageName`tCombo Arts Cooldowns"
    $updated = $updated -creplace '(?m)^Xeno Combat Tools\tShow DPS Meter(?=\r?$)', "$packageName`tDPS Meter"
    $updated = $updated -creplace '(?m)^Xeno Combat Tools\tShow Combo Arts Cooldowns(?=\r?$)', "$packageName`tCombo Arts Cooldowns"
    if ($migrate) {
        $updated = $updated -creplace '(?m)^Party DPS\tShow Party DPS(?=\r?$)', "$packageName`tDPS Meter"
        $updated = $updated -creplace '(?m)^Party DPS\tShow AI Art Cooldowns(?=\r?$)', "$packageName`tCombo Arts Cooldowns"
        $updated = $updated -creplace '(?m)^Party DPS\tKeep visible in menus and cutscenes(?:\r?\n|\r?$)', ''
    }
    return $updated
}

function Assert-GameClosed {
    if (Get-Process -Name xcde -ErrorAction SilentlyContinue | Where-Object { $_.Path -ieq $game }) {
        throw 'Close the regular Monado Next game before changing its executable.'
    }
}

function Write-AtomicText([string]$path, [string]$content) {
    $temp = "$path.$([Guid]::NewGuid().ToString('N')).tmp"
    try {
        [IO.File]::WriteAllText($temp, $content, [Text.UTF8Encoding]::new($false))
        Move-AtomicFile $temp $path
    } finally {
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
    }
}

function Move-AtomicFile([string]$source, [string]$target) {
    if (Test-Path -LiteralPath $target) {
        [IO.File]::Replace($source, $target, [NullString]::Value)
    } else {
        [IO.File]::Move($source, $target)
    }
}

function Install-Executable([string]$source) {
    $temp = Join-Path $install ("xcde.dps.$([Guid]::NewGuid().ToString('N')).tmp")
    try {
        Copy-Item -LiteralPath $source -Destination $temp
        if ((Hash $temp) -ne (Hash $source)) { throw 'The staged executable copy failed its checksum.' }
        Move-AtomicFile $temp $game
    } finally {
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
    }
}

function Install-ModDll([string]$source) {
    $temp = Join-Path $install ("xeno-combat-tools.$([Guid]::NewGuid().ToString('N')).tmp")
    try {
        Copy-Item -LiteralPath $source -Destination $temp
        if ((Hash $temp) -ne (Hash $source)) { throw 'The staged mod DLL checksum differs.' }
        Move-AtomicFile $temp (Join-Path $install 'xeno-combat-tools.dll')
        Write-AtomicText (Join-Path $install 'xeno-combat-tools.dll.sha256') ((Hash $source).ToLowerInvariant() + "`n")
    } finally { if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp } }
}

function Invoke-RollbackStep([string]$label, [scriptblock]$action, [Collections.Generic.List[string]]$failures) {
    try { & $action }
    catch { $failures.Add(("{0}: {1}" -f $label, $_.Exception.Message)) }
}

function Remove-OwnedCombatPackage([string]$folder) {
    if (!(Test-Path -LiteralPath $folder -PathType Container)) { return }
    $resolved = [IO.Path]::GetFullPath($folder)
    if (!$resolved.StartsWith([IO.Path]::GetFullPath((Join-Path $install 'monado-data')) + '\') -or
        ((Get-Item -LiteralPath $folder).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'The package path is redirected or outside Monado data; it was not removed.'
    }
    $children = @(Get-ChildItem -LiteralPath $folder -Force)
    if ($children.Count -ne 1 -or $children[0].Name -ne 'cheats' -or !$children[0].PSIsContainer -or
        ($children[0].Attributes -band [IO.FileAttributes]::ReparsePoint)) { return }
    $files = @(Get-ChildItem -LiteralPath $children[0].FullName -Force)
    if ($files.Count -ne 1 -or $files[0].Name -ne 'BB7B2F62784F5FAA.txt' -or $files[0].PSIsContainer -or
        ($files[0].Attributes -band [IO.FileAttributes]::ReparsePoint)) { return }
    $path = $files[0].FullName
    if (!(Test-CurrentCheat $path) -and !(Test-PreviousCheat $path) -and (Hash $path) -notin $supersededCheatHashes) { return }
    Remove-Item -LiteralPath $path
    [IO.Directory]::Delete($children[0].FullName)
    [IO.Directory]::Delete($resolved)
}

$lock = [Threading.Mutex]::new($false, 'Local\MonadoNextPartyDpsInstaller')
$ownsLock = $false
try {
    Write-XenoStage 10 'Checking Monado Next and saved installation'
    try { $ownsLock = $lock.WaitOne(0) }
    catch [Threading.AbandonedMutexException] { $ownsLock = $true }
    if (!$ownsLock) { throw 'Another Xeno Combat Tools installation is in progress.' }
    if ((Get-Content -LiteralPath (Join-Path $package 'VERSION') -Raw).Trim() -ne '0.1.7') {
        throw 'Xeno Combat Tools supports Monado Next 0.1.7 with the checked 2.0.0 game build.'
    }
    if ((Hash (Join-Path $package 'config/sites-main.txt')) -ne $siteHash) {
        throw 'The selected Monado Next package uses a different hook configuration.'
    }
    if (!(Test-Path -LiteralPath $python -PathType Leaf)) {
        throw 'The Monado Next build tools are missing. Use the launcher package that originally built the game.'
    }
    $runtimeHash = Hash $runtime
    if (!$Uninstall -and $runtimeHash -ne $supportedRuntimeHash) {
        throw 'The installed runtime does not match the Monado Next 0.1.7 runtime checked for this release.'
    }
    $bundledRuntime = Join-Path $package 'runtime/xc2_rt.dll'
    if (!$Uninstall -and (Test-Path -LiteralPath $bundledRuntime -PathType Leaf) -and
        (Hash $bundledRuntime) -ne $supportedRuntimeHash) {
        throw 'The launcher is configured to sync a different runtime on its next launch.'
    }
    $fileManager = Join-Path $projectRoot 'installer/xeno_files.py'
    & $python -B $fileManager --install $install --target monado --action migrate
    if ($LASTEXITCODE) { throw 'The existing Xeno installer files could not be migrated safely.' }
    $currentHash = Hash $game
    $currentMarker = (Get-Content -LiteralPath $marker -Raw).Trim()
    $previous = $null
    if (Test-Path -LiteralPath $manifest -PathType Leaf) {
        $previous = Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
    }
    if ($currentMarker -ne "$siteHash $currentHash") {
        throw 'The launcher hook marker does not match the current executable. Use Monado Next to finish or repair its build.'
    }
    $stockHash = if ($previous) { $previous.OriginalExeSha256 } else { $currentHash }
    if ($stockHash -notmatch '^[0-9A-Fa-f]{64}$') { throw 'The original executable checksum is missing from the installation record.' }
    $stockMarker = "$siteHash $stockHash"
    if ($currentHash -ne $stockHash -and (!$previous -or $currentHash -ne $previous.MeterExeSha256)) {
        throw 'The current executable is neither the supported stock build nor an installed build recorded by this installer.'
    }
    if (Test-Path -LiteralPath $original -PathType Leaf) {
        if ((Hash $original) -ne $stockHash) { throw 'The original executable backup has an unexpected checksum.' }
    } elseif ($currentHash -ne $stockHash) {
        throw 'The original executable backup is missing.'
    }
    if ((Test-Path -LiteralPath $originalMarker) -and (Get-Content -LiteralPath $originalMarker -Raw).Trim() -ne $stockMarker) {
        throw 'The original launcher hook marker backup has unexpected content.'
    }

    $dllLive = Join-Path $install 'xeno-combat-tools.dll'
    $pinLive = Join-Path $install 'xeno-combat-tools.dll.sha256'
    $priorPinExists = Test-Path -LiteralPath $pinLive -PathType Leaf
    $priorDllHash = if (Test-Path -LiteralPath $dllLive -PathType Leaf) { Hash $dllLive }
    if ($priorDllHash -and (!$previous -or !$previous.PayloadDllSha256 -or $priorDllHash -ne $previous.PayloadDllSha256)) {
        throw 'A DLL not recorded as ours occupies xeno-combat-tools.dll. It will not be overwritten or removed.'
    }
    if ((Test-Path -LiteralPath $dllLive) -and ((Get-Item -LiteralPath $dllLive).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'The mod DLL path is redirected; nothing will be overwritten.'
    }
    if ($priorPinExists -and (!$priorDllHash -or (Get-Content -LiteralPath $pinLive -Raw).Trim() -ine $priorDllHash)) {
        throw 'An unrecorded checksum file will not be overwritten or removed.'
    }
    if ($priorPinExists -and ((Get-Item -LiteralPath $pinLive).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'The checksum path is redirected; nothing will be changed.'
    }
    if ($Uninstall) {
        if ($BuildOnly) { throw 'Choose either -BuildOnly or -Uninstall.' }
        if (!$previous) {
            Assert-CombatToolsAbsent
            Write-Output '@xeno-result already-removed'
            Write-Output 'Xeno Combat Tools is already uninstalled from this Monado Next game folder.'
            return
        }
        Assert-GameClosed
        Write-XenoStage 25 'Restoring the original executable'
        if ($currentHash -ne $stockHash) { Install-Executable $original }
        if ($currentMarker -ne $stockMarker) { Write-AtomicText $marker "$stockMarker`n" }
        if ($priorDllHash) { Remove-Item -LiteralPath $dllLive }
        if ($priorPinExists) { Remove-Item -LiteralPath $pinLive }
        Write-XenoStage 60 'Removing Combat Tools profile entries'
        foreach ($installedProfile in @($previous.Profiles)) {
            foreach ($name in $packageName, $legacyName) {
                $mod = Join-Path $install "monado-data/profiles/$installedProfile/mods/$name"
                Remove-OwnedCombatPackage $mod
            }
        }
        $retired = Join-Path $install 'monado-data/removed-mods'
        if (Test-Path -LiteralPath $retired -PathType Container) {
            foreach ($folder in Get-ChildItem -LiteralPath $retired -Directory) {
                if ($folder.Name -match '^[0-9][0-9_.-]+_(?:Party DPS|Xeno Combat Tools)$') {
                    Remove-OwnedCombatPackage $folder.FullName
                }
            }
            if (@(Get-ChildItem -LiteralPath $retired -Force).Count -eq 0) { [IO.Directory]::Delete($retired) }
        }
        if ((Hash $runtime) -ne $runtimeHash) { throw 'The runtime DLL changed outside this installer during the operation.' }
        Write-XenoStage 85 'Cleaning up mod settings and backups'
        & $python -B $fileManager --install $install --target monado --action cleanup
        if ($LASTEXITCODE) { throw 'Stock restored, but some mod files could not be cleaned up. See the error above.' }
        Write-Output 'Original executable restored; owned mod files, settings and backups removed.'
        return
    }

    if (!$BuildOnly) { Assert-GameClosed }
    $buildArgs = @((Join-Path $PSScriptRoot 'build.py'), '--package', $package, '--install', $install,
        '--baseline', $baseline, '--original-sha256', $stockHash)
    if (Test-Path -LiteralPath $original -PathType Leaf) { $buildArgs += @('--original', $original) }
    $candidate = Join-Path $projectRoot 'stage/xcde.dps-next.exe'
    $dllCandidate = Join-Path $projectRoot 'stage/monado/xeno-combat-tools.dll'
    $zig = Join-Path $baseline 'tools/build/zig/zig.exe'
    $include = Join-Path $baseline 'third_party/nxrecomp/recomp/include'
    $supportRoot = if (Test-Path -LiteralPath (Join-Path $projectRoot 'src/xeno_dll.py')) { Join-Path $projectRoot 'src' } else { Join-Path $projectRoot 'installer/runtime' }
    $dllBuilder = Join-Path $supportRoot 'xeno_dll.py'
    $loaderFingerprint = & $python -B $dllBuilder --target Monado --zig $zig --include $include --fingerprint-only
    if ($LASTEXITCODE) { throw 'Could not validate the DLL loader contract.' }
    $needsLoader = !$previous -or $currentHash -eq $stockHash -or $previous.LoaderFingerprint -ne $loaderFingerprint
    if ($UpdateModOnly -and $needsLoader) { throw 'This installation needs its one-time loader upgrade before DLL-only updates.' }
    Write-XenoStage 30 $(if (Test-Path -LiteralPath (Join-Path $projectRoot 'installer/payloads')) { 'Checking the prebuilt mod DLL' } else { 'Building the development mod DLL' })
    & $python -B $dllBuilder --target Monado --zig $zig --include $include --output $dllCandidate
    if ($LASTEXITCODE) { throw 'The mod DLL build failed; the installed game is unchanged.' }
    $dllHash = Hash $dllCandidate
    if ($BuildOnly -or $Rebuild -or $needsLoader) {
        Write-XenoStage 45 'Building the first-time game loader; this can take a few minutes'
        & $python -X utf8 @buildArgs
        if ($LASTEXITCODE) { throw 'The local loader executable could not be rebuilt.' }
        $meterHash = Hash $candidate
    } else {
        $meterHash = $currentHash
        Write-XenoStage 65 'Existing loader is compatible; keeping the executable'
    }
    if ($BuildOnly) {
        Write-Output "Prepared $candidate"
        return
    }

    Assert-GameClosed
    if ((Hash $game) -ne $currentHash -or (Get-Content -LiteralPath $marker -Raw).Trim() -ne $currentMarker) {
        throw 'Monado Next changed during the build. Run the installer again after the update finishes.'
    }
    $null = New-Item -ItemType Directory -Path $state -Force
    if (!(Test-Path -LiteralPath $original)) {
        $backupTemp = Join-Path $state 'xcde.backup-pending.exe'
        Copy-Item -LiteralPath $game -Destination $backupTemp -Force
        if ((Hash $backupTemp) -ne $stockHash) { throw 'The original executable backup could not be verified.' }
        Move-AtomicFile $backupTemp $original
    }
    if (!(Test-Path -LiteralPath $originalMarker)) { Write-AtomicText $originalMarker "$stockMarker`n" }

    $modsRoot = Join-Path $install "monado-data/profiles/$Profile/mods"
    $mod = Join-Path $modsRoot $packageName
    $legacy = Join-Path $modsRoot $legacyName
    $installedCheat = Join-Path $mod 'cheats/BB7B2F62784F5FAA.txt'
    $legacyCheat = Join-Path $legacy 'cheats/BB7B2F62784F5FAA.txt'
    $selectionFiles = @{}
    $changedSelections = [Collections.Generic.List[string]]::new()
    $migrate = Test-Path -LiteralPath $legacy
    $freshPackage = !$migrate -and !(Test-Path -LiteralPath $mod)
    $migrated = $false
    $upgrade = $false
    $cheatReplaced = $false
    if ($migrate) {
        if (Test-Path -LiteralPath $mod) { throw "Both combat meter packages already exist in '$Profile'." }
    } elseif (Test-Path -LiteralPath $mod) {
        if (!(Test-Path -LiteralPath $installedCheat -PathType Leaf)) {
            throw "The profile already contains a different package: $mod"
        }
        $upgrade = !(Test-CurrentCheat $installedCheat)
    }
    if ($migrate -or $upgrade) {
        $priorFolder = if ($migrate) { $legacy } else { $mod }
        $priorCheatPath = if ($migrate) { $legacyCheat } else { $installedCheat }
        foreach ($path in (Split-Path -Parent $modsRoot), $modsRoot, $priorFolder, (Split-Path -Parent $priorCheatPath), $priorCheatPath) {
            $item = Get-Item -LiteralPath $path
            if ($item.FullName -ne [IO.Path]::GetFullPath($path) -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                throw "The existing package path could not be verified: $path"
            }
        }
        $priorCheat = [IO.File]::ReadAllText($priorCheatPath)
        if (($migrate -and (Hash $priorCheatPath) -notin $supersededCheatHashes) -or
            ($upgrade -and !(Test-PreviousCheat $priorCheatPath))) {
            throw "The existing package contains an unrecognized cheat file: $priorCheatPath"
        }
        foreach ($file in '.cheats_enabled.tsv', '.disabled.txt') {
            $path = Join-Path $modsRoot $file
            if (Test-Path -LiteralPath $path -PathType Leaf) {
                if ((Get-Item -LiteralPath $path).Attributes -band [IO.FileAttributes]::ReparsePoint) {
                    throw "The profile selection file is a link: $path"
                }
                $selectionFiles[$path] = [IO.File]::ReadAllText($path)
            }
        }
    }
    if ($freshPackage) {
        foreach ($file in '.cheats_enabled.tsv', '.disabled.txt') {
            $path = Join-Path $modsRoot $file
            if ((Test-Path -LiteralPath $path) -and ((Get-Item -LiteralPath $path).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                throw "The profile selection file is a link: $path"
            }
            $selectionFiles[$path] = if (Test-Path -LiteralPath $path -PathType Leaf) { [IO.File]::ReadAllText($path) } else { $null }
        }
    }
    $registered = @(@($previous.Profiles) + @($Profile) | Where-Object { $_ } | Select-Object -Unique)
    $priorExecutable = $original
    $priorManifest = if (Test-Path -LiteralPath $manifest) { Get-Content -LiteralPath $manifest -Raw }
    if ($currentHash -ne $stockHash -and $currentHash -ne $meterHash) {
        $priorExecutable = Join-Path $state "xcde.previous.$currentHash.exe"
        if (!(Test-Path -LiteralPath $priorExecutable)) {
            [IO.File]::Copy($game, $priorExecutable)
        }
        if ((Hash $priorExecutable) -ne $currentHash) { throw 'The preceding DPS executable backup could not be verified.' }
    }
    $priorDllBackup = $null
    if ($priorDllHash) {
        $priorDllBackup = Join-Path $state "dll.previous.$priorDllHash.dll"
        if (!(Test-Path -LiteralPath $priorDllBackup)) { Copy-Item -LiteralPath $dllLive -Destination $priorDllBackup }
        if ((Hash $priorDllBackup) -ne $priorDllHash) { throw 'The previous mod DLL backup does not match.' }
    }
    $nextManifest = ([ordered]@{
        PackageVersion = $release
        PayloadRevision = $payloadRevision
        MeterExeSha256 = $meterHash
        LoaderFingerprint = $loaderFingerprint
        PayloadDllSha256 = $dllHash
        OriginalExeSha256 = $stockHash
        Profiles = $registered
    } | ConvertTo-Json) + "`n"
    try {
        Write-XenoStage 75 'Applying Combat Tools and preserving existing mods'
        if ($needsLoader -and $previous -and !$previous.LoaderFingerprint) {
            # Restore only this mod's recorded prior executable, retaining all
            # profile packages, selections, saves, assets and runtime DLLs.
            Install-Executable $original
            Write-AtomicText $marker "$stockMarker`n"
            if ((Hash $game) -ne $stockHash) { throw 'The old linked mod could not be cleanly restored.' }
            Write-Output 'Restored the old linked mod to its verified original before applying the DLL loader.'
        }
        if ($currentHash -ne $meterHash -or (Hash $game) -ne $meterHash) {
            Install-Executable $candidate
            Write-AtomicText $marker "$siteHash $meterHash`n"
        }
        if ((Hash $game) -ne $meterHash -or (Hash $runtime) -ne $runtimeHash) {
            throw 'The final executable or runtime checksum does not match the installation record.'
        }
        Install-ModDll $dllCandidate
        if ((Hash $dllLive) -ne $dllHash) { throw 'The installed mod DLL checksum differs.' }
        Write-AtomicText $manifest $nextManifest
        if ($migrate) {
            [IO.Directory]::Move($legacy, $mod)
            $migrated = $true
        }
        if ($migrate -or $upgrade) {
            Write-AtomicText $installedCheat ([IO.File]::ReadAllText($cheat))
            $cheatReplaced = $true
            foreach ($path in $selectionFiles.Keys) {
                $text = $selectionFiles[$path]
                if ([IO.Path]::GetFileName($path) -eq '.disabled.txt') {
                    $updated = if ($migrate) { $text -creplace '(?m)^Party DPS(?=\r?$)', $packageName } else { $text }
                } else {
                    $updated = Convert-CombatSelections $text $migrate
                }
                if ($updated -cne $text) {
                    Write-AtomicText $path $updated
                    $changedSelections.Add($path)
                }
            }
        } elseif (!(Test-Path -LiteralPath $mod)) {
            & $python -X utf8 (Join-Path $package 'tools/local_data.py') $install import-cheats $Profile $packageName $cheat
            if ($LASTEXITCODE) { throw 'Monado Next rejected the Xeno Combat Tools profile entry.' }
        }
        if ($freshPackage) {
            Write-XenoStage 85 'Enabling Quick Arts, DPS and cooldowns for this new installation'
            foreach ($path in $selectionFiles.Keys) { if (!$changedSelections.Contains($path)) { $changedSelections.Add($path) } }
            & $python -B $fileManager --install $install --target monado --action defaults --profile $Profile
            if ($LASTEXITCODE) { throw 'Could not enable the new Combat Tools defaults.' }
        }
    } catch {
        $installError = $_
        $rollbackErrors = [Collections.Generic.List[string]]::new()
        if ($cheatReplaced) {
            Invoke-RollbackStep 'Cheat file' { Write-AtomicText $installedCheat $priorCheat } $rollbackErrors
        }
        if ($migrated) {
            Invoke-RollbackStep 'Package folder' { [IO.Directory]::Move($mod, $legacy) } $rollbackErrors
        }
        foreach ($path in $changedSelections) {
            Invoke-RollbackStep "Profile selection $path" {
                if ($null -eq $selectionFiles[$path]) { if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path } }
                else { Write-AtomicText $path $selectionFiles[$path] }
            } $rollbackErrors
        }
        Invoke-RollbackStep 'Executable' {
            $now = Hash $game
            if ($now -ne $currentHash) {
                if ($now -notin @($meterHash, $stockHash)) { throw 'The executable changed externally; rollback will not overwrite it.' }
                Install-Executable $priorExecutable
            }
        } $rollbackErrors
        Invoke-RollbackStep 'Mod DLL' {
            if (Test-Path -LiteralPath $dllLive) {
                $now = Hash $dllLive
                if ($now -ne $dllHash -and $now -ne $priorDllHash) { throw 'The DLL changed externally; it will not be overwritten.' }
            }
            if ($priorDllBackup) {
                if (!(Test-Path -LiteralPath $dllLive) -or (Hash $dllLive) -ne $priorDllHash) { Install-ModDll $priorDllBackup }
                if ($priorPinExists) { Write-AtomicText $pinLive ($priorDllHash.ToLowerInvariant() + "`n") }
                elseif ((Test-Path -LiteralPath $pinLive) -and (Get-Content -LiteralPath $pinLive -Raw).Trim() -ieq $priorDllHash) { Remove-Item -LiteralPath $pinLive }
            } elseif ((Test-Path -LiteralPath $dllLive) -and (Hash $dllLive) -eq $dllHash) {
                Remove-Item -LiteralPath $dllLive
                if ((Test-Path -LiteralPath $pinLive) -and (Get-Content -LiteralPath $pinLive -Raw).Trim() -ieq $dllHash) { Remove-Item -LiteralPath $pinLive }
            }
        } $rollbackErrors
        Invoke-RollbackStep 'Launcher hook marker' {
            if ((Get-Content -LiteralPath $marker -Raw).Trim() -ne $currentMarker) {
                Write-AtomicText $marker "$currentMarker`n"
            }
        } $rollbackErrors
        Invoke-RollbackStep 'Installation manifest' {
            if ($priorManifest) {
                Write-AtomicText $manifest $priorManifest
            } elseif (Test-Path -LiteralPath $manifest -PathType Leaf) {
                Remove-Item -LiteralPath $manifest
            }
        } $rollbackErrors
        if ($rollbackErrors.Count) {
            throw ("{0}`nRollback could not restore:`n{1}" -f $installError.Exception.Message,
                ($rollbackErrors -join "`n"))
        }
        throw $installError
    }
    Write-XenoStage 95 'Saving preferences'
    Write-Output "Installed in the '$Profile' profile. New installs have all features enabled; use F1 > Cheats > Xeno Combat Tools to change them."
    if (!$needsLoader -and !$Rebuild) { Write-Output 'DLL-only update complete; the game executable is unchanged.' }
    & $python -B $fileManager --install $install --target monado --action settings
    if ($LASTEXITCODE) { throw 'The mod was installed, but its settings could not be migrated.' }
    Write-Output "Original executable backup: $original"
} finally {
    if ($ownsLock) { $lock.ReleaseMutex() }
    $lock.Dispose()
}
