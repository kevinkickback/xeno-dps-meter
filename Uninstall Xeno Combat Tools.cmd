@echo off
setlocal
title Xeno Combat Tools - Remove
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -STA -ExecutionPolicy Bypass -File "%~dp0installer\Manage Xeno Combat Tools.ps1" -Uninstall
set "result=%errorlevel%"
echo.
pause
exit /b %result%
