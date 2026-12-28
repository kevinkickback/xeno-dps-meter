# SPDX-License-Identifier: GPL-3.0-or-later
function Format-XenoProgress([int]$Percent, [string]$Message) {
    $Percent = [Math]::Max(0, [Math]::Min(100, $Percent))
    $filled = [int][Math]::Floor($Percent / 5)
    '[{0}{1}] {2,3}%  {3}' -f ('=' * $filled), (' ' * (20 - $filled)), $Percent, $Message
}
function Write-XenoStage([int]$Percent, [string]$Message) {
    if ($env:XENO_INSTALL_PROGRESS -eq '1') { Write-Output "@xeno-progress $Percent $Message" }
    else { Write-Host (Format-XenoProgress $Percent $Message) }
}
function Resolve-XenoGameFolder([string]$Path, [string]$ExeName) {
    $resolved = (Resolve-Path -LiteralPath $Path -ErrorAction Stop).ProviderPath
    if (Test-Path -LiteralPath $resolved -PathType Leaf) {
        if ([IO.Path]::GetFileName($resolved) -ine $ExeName) { throw "Choose $ExeName, not the launcher executable." }
        return Split-Path -Parent $resolved
    }
    if (Test-Path -LiteralPath (Join-Path $resolved $ExeName) -PathType Leaf) { return $resolved }
    if ($ExeName -eq 'xcde.exe') {
        $nested = Join-Path $resolved 'Game files'
        if (Test-Path -LiteralPath (Join-Path $nested $ExeName) -PathType Leaf) { return $nested }
    }
    throw "The selected location does not contain $ExeName. Choose the game executable itself; Monado Next normally keeps it inside 'Game files'."
}
