@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0collect_trace.ps1" %*
echo.
pause
