@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
if not exist "%~dp0build" mkdir "%~dp0build"
cd /d "%~dp0build"
cl /nologo /std:c++latest /O2 /W3 /EHsc /MT /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Zi /LD /I"..\src" /I"..\vendor\dhp" "..\src\Prototype.cpp" "..\vendor\dhp\HairAnalyzer.cpp" "..\vendor\dhp\PhysicsSolver.cpp" "..\vendor\dhp\DhhCompatCore.cpp" /link /OUT:TTWPlayerHairPrototype.dll /DEBUG /OPT:REF /OPT:ICF
if errorlevel 1 exit /b 1
cl /nologo /std:c++latest /O2 /W3 /EHsc /MT /DNOMINMAX /I"..\vendor\dhp" "..\vendor\dhp\HairAnalyzer.cpp" "..\vendor\dhp\PhysicsSolver.cpp" "..\vendor\dhp\DhhCompatCore.cpp" "..\tests\HairAnalyzerTests.cpp" "..\tests\PhysicsSolverTests.cpp" "..\tests\DhhCompatTests.cpp" /Fe:HairCoreTests.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /O2 /W3 /EHsc /MT /I"..\tools" "..\tools\nifdump.cpp" /Fe:HairNifInspect.exe
exit /b %errorlevel%

