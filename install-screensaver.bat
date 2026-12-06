@echo off
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install-screensaver.ps1" %*
exit /b %ERRORLEVEL%
