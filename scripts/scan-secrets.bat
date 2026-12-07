@echo off
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scan-secrets.ps1" %*
exit /b %ERRORLEVEL%
