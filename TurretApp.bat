@echo off
rem Starts the Portal Turret desktop client (Turret_firmware\tools\turret_app).
rem   TurretApp.bat            the turret on USB if plugged in, otherwise its WiFi (192.168.4.1)
rem   TurretApp.bat COM3       a given COM port
rem   TurretApp.bat 192.168.1.42   or an address (portal-turret.local, 127.0.0.1:8080 for the simulator)
rem First run: creates a Python environment next to the application (.venv)
rem and installs its libraries (about 100 MB, a few minutes). Needs Python 3.10+.
setlocal
set "APP=%~dp0Turret_firmware\tools\turret_app"
set "VENV=%APP%\.venv"

if not exist "%VENV%\Scripts\python.exe" (
    echo Premier lancement : creation de l'environnement Python...
    where py >nul 2>nul && (py -3 -m venv "%VENV%") || (python -m venv "%VENV%")
    if not exist "%VENV%\Scripts\python.exe" (
        echo.
        echo Python introuvable. Installez Python 3.10 ou plus recent depuis https://www.python.org
        echo en cochant "Add python.exe to PATH", puis relancez ce fichier.
        pause
        exit /b 1
    )
)

"%VENV%\Scripts\python.exe" -c "import PySide6, pyqtgraph, serial" >nul 2>nul
if errorlevel 1 (
    echo Installation des bibliotheques ^(PySide6, pyqtgraph, pyserial^)...
    "%VENV%\Scripts\python.exe" -m pip install --disable-pip-version-check -r "%APP%\requirements.txt"
    if errorlevel 1 (
        echo.
        echo L'installation a echoue ^(connexion Internet ?^). Relancez ce fichier pour reessayer.
        pause
        exit /b 1
    )
)

set "HOST=%~1"
if "%HOST%"=="" set "HOST=auto"
start "Portal Turret" "%VENV%\Scripts\pythonw.exe" "%APP%\app.py" --host %HOST%
