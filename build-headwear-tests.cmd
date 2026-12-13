@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
if not exist "%~dp0build" mkdir "%~dp0build"
cd /d "%~dp0build"
cl /nologo /std:c++latest /O2 /W3 /EHsc /MT /DNOMINMAX /I"..\src" /I"..\vendor\dhp" /I"..\tools" "..\tools\HeadwearFitTests.cpp" "..\vendor\dhp\DhhCompatCore.cpp" "..\vendor\dhp\HairAnalyzer.cpp" "..\vendor\dhp\PhysicsSolver.cpp" /Fe:HeadwearFitTests.exe
if errorlevel 1 exit /b 1
HeadwearFitTests.exe %*
exit /b %errorlevel%

