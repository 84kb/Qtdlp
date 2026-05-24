@echo off
call "%~dp0release.cmd" msvc %*
exit /b %errorlevel%
