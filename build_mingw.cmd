@echo off
setlocal

if not exist ".tmp" mkdir ".tmp"
set TMP=%CD%\.tmp
set TEMP=%CD%\.tmp
set PATH=C:\Qt\Tools\mingw1310_64\bin;C:\Qt\Tools\CMake_64\bin;%PATH%

cmake -G "MinGW Makefiles" -S . -B build-mingw -DCMAKE_PREFIX_PATH=C:/Qt/6.10.2/mingw_64
if errorlevel 1 exit /b 1

cmake --build build-mingw -j 8
exit /b %errorlevel%
