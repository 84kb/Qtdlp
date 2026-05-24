@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
set TMP=E:\Projects\Qtdlp\.tmp\
set TEMP=E:\Projects\Qtdlp\.tmp\
set PATH=C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64;%PATH%
cmake -S . -B build
if errorlevel 1 exit /b 1
cmake --build build --config Release
exit /b %errorlevel%
