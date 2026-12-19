@echo off
setlocal
cd /d "%~dp0.."
set "PATH=%SystemRoot%\System32;%SystemRoot%;%SystemRoot%\System32\WindowsPowerShell\v1.0"
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 -no_logo || exit /b 3
if not exist Saved\Test mkdir Saved\Test
cl /fp:precise /nologo /std:c++20 /utf-8 /EHsc /O2 /W4 /I Source\AlpinRacing\Core Tools\JumpAudit.cpp /FoSaved\Test\JumpAudit.obj /Fe:Saved\Test\JumpAudit.exe || exit /b 4
if "%~1"=="" (
    Saved\Test\JumpAudit.exe > Saved\Test\JumpAudit-sc8.csv
) else (
    Saved\Test\JumpAudit.exe "%~1"
)
exit /b %errorlevel%
