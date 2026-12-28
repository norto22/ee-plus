@echo off
title @EEP_TITLE@ - install
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0@EEP_FILE_PREFIX@install.ps1" %*
echo.
pause
