@echo off
title @EEP_TITLE@ - use the @EEP_RENDERER_NAME@
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0@EEP_FILE_PREFIX@safe_renderer.ps1" -EEPlus
echo.
pause
