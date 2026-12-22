@echo off
setlocal
powershell.exe -NoLogo -NoProfile -STA -ExecutionPolicy Bypass -File "%~dp0Install Monado DPS.ps1" -Interactive -Uninstall
set "result=%errorlevel%"
echo.
pause
exit /b %result%
