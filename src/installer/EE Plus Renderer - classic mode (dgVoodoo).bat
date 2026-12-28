@echo off
title @EEP_TITLE@ - @EEP_RENDERER_NAME@ on the classic DirectDraw path
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0@EEP_FILE_PREFIX@safe_renderer.ps1" -Classic
echo.
pause
