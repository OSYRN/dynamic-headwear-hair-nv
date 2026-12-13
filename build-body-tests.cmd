@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
if not exist "%~dp0build" mkdir "%~dp0build"
cd /d "%~dp0build"
cl /nologo /std:c++latest /O2 /W3 /EHsc /MT /DNOMINMAX /I"..\src" /I"..\vendor\dhp" "..\tools\BodyGuardTests.cpp" "..\vendor\dhp\PhysicsSolver.cpp" /Fe:BodyGuardTests.exe
if errorlevel 1 exit /b 1
BodyGuardTests.exe
exit /b %errorlevel%
