@echo off
setlocal
cd /d "%~dp0"
py -3 -c "import tkinter, serial.tools.list_ports" >nul 2>nul
if not errorlevel 1 (
    start "" pyw -3 "%~dp0tools\setup_wifi.py"
    exit /b
)
python -c "import tkinter, serial.tools.list_ports" >nul 2>nul
if not errorlevel 1 (
    start "" pythonw "%~dp0tools\setup_wifi.py"
    exit /b
)
echo Wi-Fi setup needs Python 3 with Tcl/Tk and pyserial.
echo Install Python for Windows, then run this command and try again.
echo.
echo     py -3 -m pip install pyserial
echo.
pause
exit /b 1
