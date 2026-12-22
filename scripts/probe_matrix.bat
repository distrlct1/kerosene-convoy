@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0probe_matrix.ps1" %*
echo.
pause
