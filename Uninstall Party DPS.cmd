@echo off
setlocal
powershell.exe -NoLogo -NoProfile -STA -ExecutionPolicy Bypass -File "%~dp0Manage Xeno DPS.ps1" -Uninstall
set "result=%errorlevel%"
echo.
pause
exit /b %result%
