@echo off
setlocal

call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1

if not exist ".tmp" mkdir ".tmp"
set TMP=%CD%\.tmp
set TEMP=%CD%\.tmp
set PATH=C:\Qt\6.10.2\msvc2022_64\bin;%PATH%

if exist "build-msvc" rmdir /s /q "build-msvc"
cmake -G "NMake Makefiles" -S . -B build-msvc -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.10.2/msvc2022_64
if errorlevel 1 exit /b 1

cmake --build build-msvc
exit /b %errorlevel%
