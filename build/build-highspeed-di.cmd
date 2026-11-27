@echo off
setlocal
cd /d "%~dp0\.."
if not exist bin mkdir bin
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
cl -nologo -std:c++17 -O2 -EHsc -W4 -MT src\HighspeedDI.cpp -link dinput8.lib dxguid.lib ole32.lib -OUT:bin\HighspeedDI.exe || exit /b 1
exit /b 0
