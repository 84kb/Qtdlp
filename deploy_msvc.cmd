@echo off
setlocal

set ROOT=%~dp0
set BUILD_DIR=%ROOT%build-msvc\Release
set BUILD_DIR_FALLBACK=%ROOT%build-msvc
set DIST_DIR=%ROOT%dist\Qtdlp-msvc
set QT_ROOT=C:\Qt\6.10.2\msvc2022_64
set QT_BIN=C:\Qt\6.10.2\msvc2022_64\bin
set WINDEPLOYQT=%QT_BIN%\windeployqt.exe
set QTPATHS=%QT_BIN%\qtpaths.exe

if exist "%BUILD_DIR%\Qtdlp.exe" (
  set EXE_PATH=%BUILD_DIR%\Qtdlp.exe
) else if exist "%BUILD_DIR_FALLBACK%\Qtdlp.exe" (
  set EXE_PATH=%BUILD_DIR_FALLBACK%\Qtdlp.exe
) else (
  echo [ERROR] Qtdlp.exe not found in build-msvc.
  echo Build first: build_msvc.cmd
  exit /b 1
)

if not exist "%WINDEPLOYQT%" (
  echo [ERROR] windeployqt not found: %WINDEPLOYQT%
  exit /b 1
)

if exist "%DIST_DIR%" rmdir /s /q "%DIST_DIR%"
mkdir "%DIST_DIR%"
mkdir "%DIST_DIR%\i18n"

copy /y "%EXE_PATH%" "%DIST_DIR%\" >nul
if exist "%ROOT%build-msvc\qtdlp_ja.qm" copy /y "%ROOT%build-msvc\qtdlp_ja.qm" "%DIST_DIR%\i18n\" >nul
if exist "%ROOT%build-msvc\qtdlp_en.qm" copy /y "%ROOT%build-msvc\qtdlp_en.qm" "%DIST_DIR%\i18n\" >nul

"%WINDEPLOYQT%" --qtpaths "%QTPATHS%" --compiler-runtime --release --no-translations "%DIST_DIR%\Qtdlp.exe"
if errorlevel 1 (
  echo [WARN] windeployqt failed. Falling back to manual Qt runtime copy...
  copy /y "%QT_BIN%\Qt6Core.dll" "%DIST_DIR%\" >nul
  copy /y "%QT_BIN%\Qt6Gui.dll" "%DIST_DIR%\" >nul
  copy /y "%QT_BIN%\Qt6Widgets.dll" "%DIST_DIR%\" >nul
  copy /y "%QT_BIN%\Qt6Network.dll" "%DIST_DIR%\" >nul
  if exist "%QT_BIN%\D3Dcompiler_47.dll" copy /y "%QT_BIN%\D3Dcompiler_47.dll" "%DIST_DIR%\" >nul
  if exist "%QT_BIN%\dxcompiler.dll" copy /y "%QT_BIN%\dxcompiler.dll" "%DIST_DIR%\" >nul
  if exist "%QT_BIN%\dxil.dll" copy /y "%QT_BIN%\dxil.dll" "%DIST_DIR%\" >nul

  if not exist "%DIST_DIR%\platforms" mkdir "%DIST_DIR%\platforms"
  copy /y "%QT_ROOT%\plugins\platforms\qwindows.dll" "%DIST_DIR%\platforms\" >nul

  if exist "%QT_ROOT%\plugins\styles\qmodernwindowsstyle.dll" (
    if not exist "%DIST_DIR%\styles" mkdir "%DIST_DIR%\styles"
    copy /y "%QT_ROOT%\plugins\styles\qmodernwindowsstyle.dll" "%DIST_DIR%\styles\" >nul
  )
  if exist "%QT_ROOT%\plugins\imageformats" (
    if not exist "%DIST_DIR%\imageformats" mkdir "%DIST_DIR%\imageformats"
    copy /y "%QT_ROOT%\plugins\imageformats\*.dll" "%DIST_DIR%\imageformats\" >nul
  )
  if exist "%QT_ROOT%\plugins\tls\qopensslbackend.dll" (
    if not exist "%DIST_DIR%\tls" mkdir "%DIST_DIR%\tls"
    copy /y "%QT_ROOT%\plugins\tls\qopensslbackend.dll" "%DIST_DIR%\tls\" >nul
  )
)

echo [OK] Deployed to: %DIST_DIR%
echo Launch with: %DIST_DIR%\Qtdlp.exe
exit /b 0
