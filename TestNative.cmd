@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /MT /DNOMINMAX /D_WIN32_WINNT=0x0A00 /DTOUCHPAD_SMOKE_TEST /I sdk\src\api /I sdk\src\utilities TouchPadNative.cpp sdk\src\utilities\UxpAddon.cpp /link user32.lib gdi32.lib /OUT:NativeSmokeTest.exe
if errorlevel 1 exit /b 1
NativeSmokeTest.exe
