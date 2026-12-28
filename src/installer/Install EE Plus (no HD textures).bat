@echo off
title @EEP_TITLE@ - install (no HD textures)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0@EEP_FILE_PREFIX@install.ps1" -NoHD %*
echo.
pause
