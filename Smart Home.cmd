@echo off
setlocal
cd /d "%~dp0"
where uv >nul 2>nul
if errorlevel 1 (
    echo Install uv from https://docs.astral.sh/uv/getting-started/installation/ and retry.
    pause
    exit /b 1
)
uv run --with esptool==5.7.0 python -B tools\smart_home.py
set result=%errorlevel%
pause
exit /b %result%
