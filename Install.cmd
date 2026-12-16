@echo off
setlocal DisableDelayedExpansion
set "quiet="
if /i "%~1"=="--quiet" set "quiet=-Quiet"
if not exist "%~dp0scripts\install.ps1" (
    echo Extract the entire First Light VR ZIP before running Install.cmd.
    if not defined quiet pause
    exit /b 1
)
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -STA -ExecutionPolicy Bypass -File "%~dp0scripts\install.ps1" %quiet%
set "result=%errorlevel%"
if not "%result%"=="0" if not defined quiet if not "%result%"=="2" pause
exit /b %result%
