@echo off
setlocal

set ROOT=%~dp0
set BUILD_DIR=%ROOT%build-mingw
set DIST_DIR=%ROOT%dist\Qtdlp
set QT_BIN=C:\Qt\6.10.2\mingw_64\bin
set WINDEPLOYQT=%QT_BIN%\windeployqt.exe
set QTPATHS=%QT_BIN%\qtpaths.exe
set PATH=%QT_BIN%;%PATH%

if not exist "%BUILD_DIR%\Qtdlp.exe" (
  echo [ERROR] %BUILD_DIR%\Qtdlp.exe not found.
  echo Build first: build_mingw.cmd
  exit /b 1
)

if not exist "%WINDEPLOYQT%" (
  echo [ERROR] windeployqt not found: %WINDEPLOYQT%
  exit /b 1
)
if not exist "%QTPATHS%" (
  echo [ERROR] qtpaths not found: %QTPATHS%
  exit /b 1
)

if exist "%DIST_DIR%" rmdir /s /q "%DIST_DIR%"
mkdir "%DIST_DIR%"
mkdir "%DIST_DIR%\i18n"

copy /y "%BUILD_DIR%\Qtdlp.exe" "%DIST_DIR%\" >nul
if exist "%BUILD_DIR%\qtdlp_ja.qm" copy /y "%BUILD_DIR%\qtdlp_ja.qm" "%DIST_DIR%\i18n\" >nul
if exist "%BUILD_DIR%\qtdlp_en.qm" copy /y "%BUILD_DIR%\qtdlp_en.qm" "%DIST_DIR%\i18n\" >nul

"%WINDEPLOYQT%" --qtpaths "%QTPATHS%" --compiler-runtime --release --no-translations "%DIST_DIR%\Qtdlp.exe"
if errorlevel 1 (
  echo [ERROR] windeployqt failed.
  exit /b 1
)

echo [OK] Deployed to: %DIST_DIR%
echo Launch with: %DIST_DIR%\Qtdlp.exe
exit /b 0
