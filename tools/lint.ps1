# SPDX-License-Identifier: GPL-3.0-or-later
#requires -Version 5.1
param([string]$Python = 'python', [string]$Actionlint = 'actionlint')
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    & $Python -m ruff check src installer tools
    if ($LASTEXITCODE) { throw 'Python lint failed.' }
    & $Actionlint
    if ($LASTEXITCODE) { throw 'GitHub Actions lint failed.' }
    $scripts = @(Get-ChildItem installer, tools, .github/scripts -Recurse -Filter '*.ps1')
    foreach ($script in $scripts) {
        $tokens = $null
        $parseErrors = $null
        $null = [Management.Automation.Language.Parser]::ParseFile($script.FullName, [ref]$tokens, [ref]$parseErrors)
        if ($parseErrors) { throw ($parseErrors | Out-String) }
    }
    Write-Output "PASS: Python correctness, GitHub Actions, and $($scripts.Count) PowerShell scripts"
} finally { Pop-Location }
