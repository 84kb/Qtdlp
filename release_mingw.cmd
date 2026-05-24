@echo off
call "%~dp0release.cmd" mingw %*
exit /b %errorlevel%
