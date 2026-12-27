@echo off
rem Drag the game folder onto this file, or run it and paste the path. Add -Uninstall to restore.
setlocal
set "GAME=%~1"
if "%GAME%"=="" set /p "GAME=Warband folder (the one with mb_warband.exe): "
if not defined GAME exit /b 1
set "GAME=%GAME:"=%"
if "%GAME:~-1%"=="\" set "GAME=%GAME:~0,-1%"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\install.ps1" -GameDir "%GAME%" %2
pause
