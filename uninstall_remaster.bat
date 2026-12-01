@echo off
setlocal DisableDelayedExpansion
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0uninstall_remaster.ps1" %*
set "result=%errorlevel%"
if "%~1"=="" pause
exit /b %result%
