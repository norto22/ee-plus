@echo off
title @EEP_TITLE@ - uninstall
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0@EEP_FILE_PREFIX@uninstall.ps1" %*
echo.
pause
