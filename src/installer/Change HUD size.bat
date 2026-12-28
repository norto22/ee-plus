@echo off
title @EEP_TITLE@ - HUD and text size
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0@EEP_FILE_PREFIX@hudsize.ps1" %*
echo.
pause
