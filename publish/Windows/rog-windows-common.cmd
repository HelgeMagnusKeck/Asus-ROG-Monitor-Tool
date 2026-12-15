@echo off
rem Shared implementation behind the .cmd scripts in this folder.
rem
rem Not meant to be run directly. Each entry script calls it as
rem
rem     rog-windows-common.cmd build^|installer [--clean]
rem
rem build      configures and builds the repository in Release into
rem            REPO\build-windows -- the tree setup.iss packs from -- and
rem            runs the tests.
rem installer  builds the same, then compiles setup.iss with Inno Setup into
rem            Output\.
rem --clean    deletes the build directory first (full rebuild).
rem
rem It finds Visual Studio itself (vswhere), so it runs from a plain
rem double-click: the x64 or ARM64 build tools, whichever the machine is,
rem and the CMake and Ninja Visual Studio ships with them.
setlocal EnableExtensions

set "ACTION=%~1"
set "CLEAN=0"
if /i "%~2"=="--clean" set "CLEAN=1"

rem This folder is publish\Windows: the repository is two levels up.
set "SCRIPT_DIR=%~dp0"
for %%I in ("%SCRIPT_DIR%..\..") do set "REPO=%%~fI"
set "BUILD_DIR=%REPO%\build-windows"

if not exist "%REPO%\CMakeLists.txt" (
    echo Error: no repository at "%REPO%".
    goto :fail
)
set "VERSION="
for /f "tokens=3" %%V in ('findstr /c:"project(RogMonitorTool VERSION" "%REPO%\CMakeLists.txt"') do set "VERSION=%%V"

rem ---------------------------------------------------------------------
rem Visual Studio's C++ build tools for this machine, unless a developer
rem prompt already has them on PATH.
rem
rem The machine's own architecture is the one built for: x64, or ARM64 on a
rem Windows on Arm machine (PROCESSOR_ARCHITEW6432 when this prompt itself
rem runs emulated). ROG_ARCH=x64 or ROG_ARCH=arm64 names one.
set "ARCH=%ROG_ARCH%"
if not defined ARCH set "ARCH=%PROCESSOR_ARCHITEW6432%"
if not defined ARCH set "ARCH=%PROCESSOR_ARCHITECTURE%"
if /i "%ARCH%"=="AMD64" set "ARCH=x64"
if /i "%ARCH%"=="ARM64" set "ARCH=arm64"
if /i "%ARCH%"=="x64" (
    set "VCCOMPONENT=Microsoft.VisualStudio.Component.VC.Tools.x86.x64"
    set "VCVARS=vcvars64.bat"
) else if /i "%ARCH%"=="arm64" (
    set "VCCOMPONENT=Microsoft.VisualStudio.Component.VC.Tools.ARM64"
    set "VCVARS=vcvarsarm64.bat"
) else (
    echo Error: no build for the architecture "%ARCH%"; ROG_ARCH=x64 or arm64.
    goto :fail
)
where cl >nul 2>nul
if not errorlevel 1 goto :have_vs
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto :no_vs
set "VSINSTALL="
for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires %VCCOMPONENT% -property installationPath`) do set "VSINSTALL=%%I"
if not defined VSINSTALL goto :no_vs
echo Visual Studio: %VSINSTALL%
rem vcvars asks vswhere itself, by name.
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%VSINSTALL%\VC\Auxiliary\Build\%VCVARS%" >nul
where cl >nul 2>nul
if errorlevel 1 goto :no_vs
rem CMake and Ninja as Visual Studio's C++ CMake tools ship them.
set "VSCMAKE=%VSINSTALL%\Common7\IDE\CommonExtensions\Microsoft\CMake"
if exist "%VSCMAKE%\CMake\bin\cmake.exe" set "PATH=%VSCMAKE%\CMake\bin;%VSCMAKE%\Ninja;%PATH%"
:have_vs
where cmake >nul 2>nul
if errorlevel 1 goto :no_cmake
where ninja >nul 2>nul
if errorlevel 1 goto :no_cmake

rem ---------------------------------------------------------------------
rem Build.
echo.
echo Source  : %REPO%
echo Version : %VERSION%
echo Arch    : %ARCH%
echo Output  : %BUILD_DIR%
echo.

if not "%CLEAN%"=="1" goto :cleaned
if not exist "%BUILD_DIR%" goto :cleaned
echo Removing "%BUILD_DIR%" ...
rmdir /s /q "%BUILD_DIR%"
:cleaned

cmake -S "%REPO%" -B "%BUILD_DIR%" -G Ninja -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 goto :fail
cmake --build "%BUILD_DIR%"
if errorlevel 1 goto :fail
if not exist "%BUILD_DIR%\RogMonitorTool.exe" (
    echo Error: the build finished but "%BUILD_DIR%\RogMonitorTool.exe" is missing.
    goto :fail
)
echo.
echo Testing ...
ctest --test-dir "%BUILD_DIR%" --output-on-failure
if errorlevel 1 goto :fail
echo.
echo Build done:
echo   %BUILD_DIR%\RogMonitorTool.exe
echo   %BUILD_DIR%\rog-monitor-cli.exe

if /i not "%ACTION%"=="installer" goto :done

rem ---------------------------------------------------------------------
rem Installer.
set "ISCC="
if exist "%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not defined ISCC if exist "%ProgramFiles%\Inno Setup 6\ISCC.exe" set "ISCC=%ProgramFiles%\Inno Setup 6\ISCC.exe"
if not defined ISCC if exist "%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe" set "ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if not defined ISCC for /f "delims=" %%P in ('where iscc 2^>nul') do if not defined ISCC set "ISCC=%%P"
if not defined ISCC goto :no_iscc

echo.
echo Compiling the installer ...
rem Up to five times, each a little longer after the last: the virus scanner
rem opens the new setup program while Inno Setup is still putting its icon
rem in, and the compile then fails with "EndUpdateResource failed (110)".
set /a TRY=0
:iscc_again
set /a TRY+=1
"%ISCC%" /Qp /DArch=%ARCH% "%SCRIPT_DIR%setup.iss"
if not errorlevel 1 goto :iscc_done
if %TRY% geq 5 goto :fail
set /a WAIT=TRY*2
echo Inno Setup failed (attempt %TRY% of 5) -- usually the virus scanner holding the new file. Trying again in %WAIT% s ...
timeout /t %WAIT% /nobreak >nul
goto :iscc_again
:iscc_done
echo.
echo Installer done, in:
echo   %SCRIPT_DIR%Output
dir /b /o-d "%SCRIPT_DIR%Output\*.exe" 2>nul
goto :done

rem ---------------------------------------------------------------------
:no_vs
echo Error: no Visual Studio with the C++ %ARCH% build tools was found.
echo Install Visual Studio (Community will do) with "Desktop development with C++".
goto :fail

:no_cmake
echo Error: CMake or Ninja was not found. They come with Visual Studio's
echo "C++ CMake tools for Windows" component; install that, or put both on PATH.
goto :fail

:no_iscc
echo Error: Inno Setup 6 was not found. Install it from https://jrsoftware.org/isdl.php
goto :fail

:done
echo.
echo Finished.
endlocal & exit /b 0

:fail
echo.
echo FAILED.
endlocal & exit /b 1
