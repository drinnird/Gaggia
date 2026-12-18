@echo off
cd /d "%~dp0"
powershell.exe -NoProfile -STA -ExecutionPolicy Bypass -File "%~dp0WP58-HTTPS-Test.ps1"
if errorlevel 1 echo Test failed; preserve the output.
pause
