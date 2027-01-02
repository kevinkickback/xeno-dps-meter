# SPDX-License-Identifier: GPL-3.0-or-later
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$installer = Join-Path $root 'installer/monado-next/Install Monado Combat Tools.ps1'
$tokens = $null; $errors = $null
$ast = [Management.Automation.Language.Parser]::ParseFile($installer, [ref]$tokens, [ref]$errors)
if ($errors.Count) { throw ($errors | Out-String) }
$names = @('Read-Cheat', 'Test-CurrentCheat', 'Test-PreviousCheat', 'Convert-CombatSelections')
foreach ($name in $names) {
    $node = $ast.FindAll({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] }, $true) |
        Where-Object Name -EQ $name
    if (@($node).Count -ne 1) { throw "Missing function: $name" }
    . ([scriptblock]::Create($node.Extent.Text))
}
$packageName = 'Xeno Combat Tools'
$cheat = Join-Path $root 'installer/monado-next/BB7B2F62784F5FAA.txt'
$current = Read-Cheat $cheat
$old = $current.Replace('[DPS Meter]', '[Show DPS Meter]').Replace('[Combo Arts Cooldowns]', '[Show Combo Arts Cooldowns]')
$parent = Join-Path $root 'obj/monado-label-checks'
[IO.Directory]::CreateDirectory($parent) > $null
$previous = Join-Path $parent 'previous.txt'
foreach ($variant in @($old, $old.Replace("`n[Quick Arts]`n40000000 00000000 00000000`n", ''))) {
    [IO.File]::WriteAllText($previous, $variant)
    if (!(Test-PreviousCheat $previous)) { throw 'Previous owned package rejected' }
}
$text = "Other Mod`tShow DPS Meter`r`nXeno Combat Tools`tShow DPS Meter`r`nXeno Combat Tools`tQuick Arts`r`n"
$expected = "Other Mod`tShow DPS Meter`r`nXeno Combat Tools`tDPS Meter`r`nXeno Combat Tools`tQuick Arts`r`n"
if ((Convert-CombatSelections $text $false) -cne $expected) { throw 'Selection migration changed enabled choices or unrelated rows' }
if ((Convert-CombatSelections $expected $false) -cne $expected) { throw 'Migration is not idempotent' }
$text = "Xeno Combat Tools`tShow Combo Arts Cooldowns`nXeno Combat Tools`tShow AI Art Cooldown`n"
if ((Convert-CombatSelections $text $false) -cne "Xeno Combat Tools`tCombo Arts Cooldowns`nXeno Combat Tools`tCombo Arts Cooldowns`n") {
    throw 'Cooldown label migration failed'
}
if ((Convert-CombatSelections "Other Mod`tKeep`n" $false) -cne "Other Mod`tKeep`n") { throw 'Off feature was enabled by migration' }
foreach ($eol in @("`n", "`r`n")) {
    $legacy = @(
        "Party DPS`tShow Party DPS",
        "Party DPS`tShow AI Art Cooldowns",
        "Party DPS`tKeep visible in menus and cutscenes",
        "Other Mod`tShow Party DPS",
        "Other Mod`tKeep visible in menus and cutscenes",
        "Party DPS`tUnknown selection",
        "Xeno Combat Tools`tQuick Arts"
    ) -join $eol
    $expectedLegacy = @(
        "Xeno Combat Tools`tDPS Meter",
        "Xeno Combat Tools`tCombo Arts Cooldowns",
        "Other Mod`tShow Party DPS",
        "Other Mod`tKeep visible in menus and cutscenes",
        "Party DPS`tUnknown selection",
        "Xeno Combat Tools`tQuick Arts"
    ) -join $eol
    if ((Convert-CombatSelections $legacy $true) -cne $expectedLegacy) { throw 'Legacy feature/visibility migration or unrelated-row preservation failed' }
    if ((Convert-CombatSelections $expectedLegacy $true) -cne $expectedLegacy) { throw 'Legacy migration is not idempotent' }
    if ((Convert-CombatSelections $legacy $false) -cne $legacy) { throw 'Legacy rows changed without legacy migration' }
    $disabled = "Party DPS`tKeep visible in menus and cutscenes" + $eol + "Other Mod`tKeep"
    if ((Convert-CombatSelections $disabled $true) -cne "Other Mod`tKeep") { throw 'Legacy migration enabled an absent feature' }
    if ((Convert-CombatSelections "Party DPS`tKeep visible in menus and cutscenes" $true) -cne '') { throw 'Final obsolete legacy row was retained' }
}
Write-Output 'PASS: Monado label migration, previous package recognition, enabled/off state, unrelated selections and idempotence'
