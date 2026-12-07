@echo off
echo Restoring hit and kill markers...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0KL2Patch.ps1" -List nohitmarkers.txt -Undo
pause
