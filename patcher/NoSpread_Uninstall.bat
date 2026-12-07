@echo off
echo Restoring original bullet spread...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0KL2Patch.ps1" -List nospread.txt -Undo
pause
