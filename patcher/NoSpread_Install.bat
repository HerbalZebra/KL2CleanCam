@echo off
echo Removing bullet spread (single-player levels)...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0KL2Patch.ps1" -List nospread.txt 
pause
