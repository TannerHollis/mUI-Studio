@echo off
rem SPDX-License-Identifier: GPL-3.0-only
rem Build mUI Studio with the newest Visual Studio and Qt, then run its tests.
rem Set QT_DIR to your Qt kit if it isn't C:\Qt\6.9.0\msvc2022_64.
setlocal
if not defined QT_DIR set "QT_DIR=C:\Qt\6.9.0\msvc2022_64"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -property installationPath`) do set "VS=%%i"
if not defined VS (echo Visual Studio not found & exit /b 1)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "PATH=%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%QT_DIR%\bin;%PATH%"
cd /d "%~dp0"
cmake -S . -B out\studio -G Ninja %CMAKE_EXTRA% -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=%QT_DIR% || exit /b 1
cmake --build out\studio || exit /b 1
ctest --test-dir out\studio --output-on-failure || exit /b 1
echo STUDIO_OK
