@echo off
setlocal EnableExtensions

set "ROOT=%~dp0"
set "TOOLCHAIN=msvc"
set "MAKE_ZIP=0"
set "SKIP_BUILD=0"
set "RUN_APP=0"

:parse_args
if "%~1"=="" goto after_args

if /I "%~1"=="msvc" (
  set "TOOLCHAIN=msvc"
  shift
  goto parse_args
)
if /I "%~1"=="mingw" (
  set "TOOLCHAIN=mingw"
  shift
  goto parse_args
)
if /I "%~1"=="--zip" (
  set "MAKE_ZIP=1"
  shift
  goto parse_args
)
if /I "%~1"=="-z" (
  set "MAKE_ZIP=1"
  shift
  goto parse_args
)
if /I "%~1"=="--skip-build" (
  set "SKIP_BUILD=1"
  shift
  goto parse_args
)
if /I "%~1"=="--run" (
  set "RUN_APP=1"
  shift
  goto parse_args
)
if /I "%~1"=="-r" (
  set "RUN_APP=1"
  shift
  goto parse_args
)
if /I "%~1"=="--help" goto usage_ok
if /I "%~1"=="-h" goto usage_ok

echo [ERROR] Unknown argument: %~1
echo.
goto usage

:after_args
if /I "%TOOLCHAIN%"=="msvc" (
  set "BUILD_SCRIPT=%ROOT%build_msvc.cmd"
  set "DEPLOY_SCRIPT=%ROOT%deploy_msvc.cmd"
  set "DIST_DIR=%ROOT%dist\Qtdlp-msvc"
) else (
  set "BUILD_SCRIPT=%ROOT%build_mingw.cmd"
  set "DEPLOY_SCRIPT=%ROOT%deploy_mingw.cmd"
  set "DIST_DIR=%ROOT%dist\Qtdlp"
)

if "%SKIP_BUILD%"=="0" (
  echo [STEP] Building (%TOOLCHAIN%)...
  call "%BUILD_SCRIPT%"
  if errorlevel 1 (
    echo [ERROR] Build failed.
    exit /b 1
  )
) else (
  echo [STEP] Skipping build.
)

echo [STEP] Deploying runtime files...
call "%DEPLOY_SCRIPT%"
if errorlevel 1 (
  echo [ERROR] Deploy failed.
  exit /b 1
)

if "%MAKE_ZIP%"=="1" (
  for /f %%I in ('powershell -NoProfile -Command "(Get-Date).ToString('yyyyMMdd-HHmmss')"') do set "STAMP=%%I"
  set "ZIP_FILE=%ROOT%dist\Qtdlp-%TOOLCHAIN%-%STAMP%.zip"
  echo [STEP] Creating archive: %ZIP_FILE%
  powershell -NoProfile -Command "Compress-Archive -Path '%DIST_DIR%\*' -DestinationPath '%ZIP_FILE%' -Force"
  if errorlevel 1 (
    echo [ERROR] Failed to create archive.
    exit /b 1
  )
  echo [OK] Archive created: %ZIP_FILE%
)

if "%RUN_APP%"=="1" (
  set "RUN_EXE=%DIST_DIR%\Qtdlp.exe"
  if not exist "%RUN_EXE%" (
    echo [ERROR] Executable not found: %RUN_EXE%
    exit /b 1
  )
  echo [STEP] Launching app: %RUN_EXE%
  start "" "%RUN_EXE%"
)

echo [OK] Release is ready: %DIST_DIR%
exit /b 0

:usage
echo Usage: release.cmd [msvc^|mingw] [--zip] [--skip-build] [--run]
echo.
echo Examples:
echo   release.cmd msvc --zip
echo   release.cmd mingw
echo   release.cmd mingw --skip-build --zip
echo   release.cmd msvc --run
exit /b 1

:usage_ok
echo Usage: release.cmd [msvc^|mingw] [--zip] [--skip-build] [--run]
echo.
echo Examples:
echo   release.cmd msvc --zip
echo   release.cmd mingw
echo   release.cmd mingw --skip-build --zip
echo   release.cmd msvc --run
exit /b 0
