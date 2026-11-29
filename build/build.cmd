@echo off
setlocal
cd /d "%~dp0\.."
if not exist bin mkdir bin
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
cl -nologo -std:c++17 -O2 -EHsc -W4 -MT -LD src\MonarkUW32.cpp -link -OUT:bin\MonarkUW32.dll || exit /b 1
cl -nologo -std:c++17 -O2 -EHsc -W4 -MT src\Injector.cpp -link -OUT:bin\Injector.exe || exit /b 1
cl -nologo -std:c++17 -O2 -EHsc -W4 -MT src\LoadTest.cpp -link -OUT:bin\LoadTest.exe || exit /b 1
cl -nologo -std:c++17 -O2 -EHsc -W4 -MT -LD src\AutoloadDInput8.cpp -Fo:bin\AutoloadDInput8.obj -link user32.lib -DEF:src\AutoloadDInput8.def -OUT:bin\dinput8.dll -IMPLIB:bin\dinput8-import.lib || exit /b 1
cl -nologo -std:c++17 -O2 -EHsc -W4 -MT src\AutoloadTest.cpp -Fo:bin\AutoloadTest.obj -link dxguid.lib ole32.lib -OUT:bin\AutoloadTest.exe || exit /b 1
exit /b 0
