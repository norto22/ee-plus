@echo off
title @EEP_TITLE@ - safe renderer
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0@EEP_FILE_PREFIX@safe_renderer.ps1" %*
echo.
pause
