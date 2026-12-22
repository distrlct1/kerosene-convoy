@echo off
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0capture_trace_count.ps1" %*
