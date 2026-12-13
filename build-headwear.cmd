@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
if not exist "%~dp0build" mkdir "%~dp0build"
cd /d "%~dp0build"
cl /nologo /std:c++latest /O2 /W3 /EHsc /MT /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Zi /LD /I"..\src" /I"..\vendor\dhp" "..\src\HeadwearPlugin.cpp" "..\vendor\dhp\DhhCompatCore.cpp" /link /OUT:DynamicHeadwearHairNV.dll /DEBUG /OPT:REF /OPT:ICF
exit /b %errorlevel%
