@echo off
rem Builds ROG Monitor Tool in Release into REPO\build-windows and runs the
rem tests.
rem
rem Double-click it, or run it from a prompt; --clean rebuilds from scratch.
rem See rog-windows-common.cmd for what it does.
call "%~dp0rog-windows-common.cmd" build %*
set "RC=%ERRORLEVEL%"
rem Kept open for a double-click, so the result can be read.
if not defined ROG_NO_PAUSE pause
exit /b %RC%
