@echo off
rem Follows the mod log.  Waits if the game has not started yet.
rem Ctrl+C closes it.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0watch-log.ps1"
pause
