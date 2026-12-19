@echo off
setlocal
cd /d "%~dp0" || exit /b 1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\Tools\PhysicsTest.ps1" -Demo
if not errorlevel 1 exit /b 0
pause
exit /b 1
