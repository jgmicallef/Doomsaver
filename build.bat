@echo off
:: Command-line build. Run from a "Developer Command Prompt for VS".
:: Usage: build.bat [Debug|Release]   (default Release)
setlocal
set CFG=%~1
if "%CFG%"=="" set CFG=Release

msbuild "%~dp0Doomsaver.sln" /nologo /m /v:minimal /p:Configuration=%CFG% /p:Platform=x64 || goto fail

echo.
echo Output:  %~dp0bin\x64\%CFG%\DoomSaver.scr
echo Test:    DoomSaver.scr /s
echo Install: right-click DoomSaver.scr ^> Install
exit /b 0

:fail
echo Build failed.
exit /b 1
