@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
cd /d "%~dp0build"
cl /nologo /std:c++latest /O2 /W3 /EHsc /MT /DNOMINMAX /I"..\src" /I"..\vendor\dhp" /I"..\tools" "..\tools\HeadwearRimTests.cpp" "..\vendor\dhp\DhhCompatCore.cpp" /Fe:HeadwearRimTests.exe
if errorlevel 1 exit /b 1
HeadwearRimTests.exe %*
exit /b %errorlevel%
