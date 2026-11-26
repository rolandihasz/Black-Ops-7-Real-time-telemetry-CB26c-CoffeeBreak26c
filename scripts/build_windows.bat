@echo off
setlocal EnableDelayedExpansion

set "VERSION=%~1"
if "%VERSION%"=="" set "VERSION=v1.0.0"

set "ROOT_DIR=%~dp0.."
for %%I in ("%ROOT_DIR%") do set "ROOT_DIR=%%~fI"

echo === Locating Visual Studio via vswhere ===
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo ERROR: vswhere.exe not found at "%VSWHERE%"
    exit /b 1
)

set "VS_PATH="
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    set "VS_PATH=%%i"
)
if not defined VS_PATH (
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do (
        set "VS_PATH=%%i"
    )
)
if not defined VS_PATH (
    echo ERROR: Visual Studio installation path not found!
    exit /b 1
)

echo === Initializing MSVC x64 Environment from "%VS_PATH%" ===
call "%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 (
    echo ERROR: vcvars64.bat failed!
    exit /b 1
)

if defined QT_ROOT_DIR (
    set "PATH=%QT_ROOT_DIR%\bin;%PATH%"
)

echo === Verifying Toolchain ===
where cl
where link
where nmake
where rc
where qmake
where windeployqt

cd /d "%ROOT_DIR%"
del /q ui_mainwindow.h ui_logindialog.h Makefile Makefile.Debug Makefile.Release .qmake.stash 2>nul

echo === Step 1: Building and Running Unit Tests ===
if exist "%ROOT_DIR%\build\tests" rmdir /s /q "%ROOT_DIR%\build\tests"
mkdir "%ROOT_DIR%\build\tests\release" 2>nul
mkdir "%ROOT_DIR%\build\tests\debug" 2>nul
pushd "%ROOT_DIR%\build\tests"

qmake "%ROOT_DIR%\tests\tests.pro" "CONFIG+=release" "CONFIG-=debug_and_release"
if errorlevel 1 (
    echo ERROR: qmake failed for tests.pro!
    popd
    exit /b 1
)

nmake
if errorlevel 1 (
    echo ERROR: nmake failed for tests.pro!
    popd
    exit /b 1
)

set "TEST_EXE="
if exist "release\cb26_tests.exe" set "TEST_EXE=%CD%\release\cb26_tests.exe"
if not defined TEST_EXE if exist "cb26_tests.exe" set "TEST_EXE=%CD%\cb26_tests.exe"
if not defined TEST_EXE if exist "debug\cb26_tests.exe" set "TEST_EXE=%CD%\debug\cb26_tests.exe"

if not defined TEST_EXE (
    echo ERROR: cb26_tests.exe was not found after nmake!
    dir /s /b
    popd
    exit /b 1
)

echo === Running Unit Tests: "!TEST_EXE!" ===
set "QT_QPA_PLATFORM=offscreen"
"!TEST_EXE!"
if errorlevel 1 (
    echo ERROR: Unit tests failed!
    popd
    exit /b 1
)
popd

echo === Step 2: Building CoffeeBreak Release Application ===
set "BUILD_DIR=%ROOT_DIR%\build\release-win"
if exist "%BUILD_DIR%" rmdir /s /q "%BUILD_DIR%"
mkdir "%BUILD_DIR%\release" 2>nul
mkdir "%BUILD_DIR%\debug" 2>nul
pushd "%BUILD_DIR%"

qmake "%ROOT_DIR%\cb26.pro" "CONFIG+=release" "CONFIG-=debug_and_release"
if errorlevel 1 (
    echo ERROR: qmake failed for cb26.pro!
    popd
    exit /b 1
)

nmake
if errorlevel 1 (
    echo ERROR: nmake failed for cb26.pro!
    popd
    exit /b 1
)

set "APP_EXE="
if exist "release\cb26.exe" set "APP_EXE=%CD%\release\cb26.exe"
if not defined APP_EXE if exist "cb26.exe" set "APP_EXE=%CD%\cb26.exe"

if not defined APP_EXE (
    echo ERROR: cb26.exe was not found after nmake!
    dir /s /b
    popd
    exit /b 1
)
popd

echo === Step 3: Staging and Deploying Windows Release Package ===
set "PKG_NAME=CoffeeBreak-%VERSION%-windows-x86_64"
set "STAGE_DIR=%ROOT_DIR%\releases\%PKG_NAME%"
set "ZIP_PATH=%ROOT_DIR%\releases\%PKG_NAME%.zip"

if exist "%STAGE_DIR%" rmdir /s /q "%STAGE_DIR%"
mkdir "%STAGE_DIR%"

copy /y "!APP_EXE!" "%STAGE_DIR%\cb26.exe" >nul
for %%A in (eagle_eye_model.pth eagle_eye_weights.bin LICENSE README.md) do (
    if exist "%ROOT_DIR%\%%A" copy /y "%ROOT_DIR%\%%A" "%STAGE_DIR%\" >nul
)

python "%ROOT_DIR%\scripts\seed_clean_db.py" "%STAGE_DIR%\coffeebreak.db"
if errorlevel 1 (
    echo ERROR: seed_clean_db.py failed!
    exit /b 1
)

windeployqt --release --no-translations "%STAGE_DIR%\cb26.exe"
if errorlevel 1 (
    echo ERROR: windeployqt failed!
    exit /b 1
)

if exist "%ZIP_PATH%" del /q "%ZIP_PATH%"
powershell -NoProfile -Command "Compress-Archive -Path '%STAGE_DIR%\*' -DestinationPath '%ZIP_PATH%' -Force"
if errorlevel 1 (
    echo ERROR: Compress-Archive failed!
    exit /b 1
)

echo === Successfully Packaged Windows Release: "%ZIP_PATH%" ===
exit /b 0
