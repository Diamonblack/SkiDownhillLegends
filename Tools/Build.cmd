@echo off
setlocal
if not "%PATH:~6200,1%"=="" set "PATH=%SystemRoot%\System32;%SystemRoot%;%SystemRoot%\System32\WindowsPowerShell\v1.0"
cd /d "%~dp0.."
set "VSROOT=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools"
if not defined VSROOT exit /b 2
call "%VSROOT%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 -no_logo || exit /b 3
if not exist Saved\Test mkdir Saved\Test
set "FLAGS=/nologo /std:c++20 /utf-8 /EHsc /O2 /W4 /fp:precise /I Source\AlpinRacing\Core /FoSaved\Test\\"
cl %FLAGS% Tools\SimTest.cpp /Fe:Saved\Test\SimTest.exe || exit /b 4
Saved\Test\SimTest.exe %* || exit /b 5
if /i "%~1"=="--physics" exit /b 0
if exist Server\Build.cmd call Server\Build.cmd || exit /b 6
exit /b 0
