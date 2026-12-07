@echo off
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0pin-actions.ps1" %*
exit /b %ERRORLEVEL%
