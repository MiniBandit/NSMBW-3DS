@echo off
rem Windows: double-click, then drag your New Super Mario Bros. Wii (USA) disc image into this window.
rem Python and devkitPro are installed first if they are missing, once you agree: tools\windows_setup.ps1.
setlocal
cd /d "%~dp0"
set "RESULT=1"
if not exist build mkdir build
powershell -NoProfile -ExecutionPolicy Bypass -File "tools\windows_setup.ps1" -PythonOut "build\python-path.txt"
if errorlevel 1 goto :end
set "PYEXE="
set /p PYEXE=<"build\python-path.txt"
if not defined PYEXE (echo Python was not found: https://www.python.org/downloads/ & goto :end)

set "NSMBW_DISC="
"%PYEXE%" "tools\build_cia.py" --unpacked
if not errorlevel 1 goto :unpacked
set /p "NSMBW_DISC=Drag your New Super Mario Bros. Wii (USA) disc image here and press Enter: "
if not defined NSMBW_DISC goto :nodisc
set "NSMBW_DISC=%NSMBW_DISC:"=%"
if not exist "%NSMBW_DISC%" goto :nodisc
:unpacked

rem An environment whose Python is gone or doesn't fit any more is made again.
".venv\Scripts\python.exe" -c "import sys; sys.exit(not ((3, 10) <= sys.version_info[:2] < (3, 16) and sys.maxsize > 2**32))" >nul 2>nul
if errorlevel 1 "%PYEXE%" -m venv --clear .venv
if not exist ".venv\Scripts\python.exe" (echo Python could not set up the .venv folder. & goto :end)
".venv\Scripts\python.exe" -c "import numpy, PIL, Crypto" >nul 2>nul
if errorlevel 1 ".venv\Scripts\python.exe" -m pip install -r requirements.txt
".venv\Scripts\python.exe" -c "import numpy, PIL, Crypto"
if errorlevel 1 (echo The Python packages did not install. Check the internet connection, delete the .venv folder and start again. & goto :end)
set "PYTHONUTF8=1"
set "PYTHONUNBUFFERED=1"
rem Shown here and kept in build-log.txt. PowerShell leaves with the build's own result.
powershell -NoProfile -ExecutionPolicy Bypass -Command "$a=@('tools\build_cia.py'); if ($env:NSMBW_DISC) { $a+=$env:NSMBW_DISC }; Set-Content 'build-log.txt' $null; & '.venv\Scripts\python.exe' @a 2>&1 | ForEach-Object { $l=$_.ToString(); $l; Add-Content 'build-log.txt' $l -Encoding UTF8 }; exit $LASTEXITCODE"
set "RESULT=%ERRORLEVEL%"
if not "%RESULT%"=="0" echo The build failed. build-log.txt has the details.
goto :end

:nodisc
echo No disc image at: "%NSMBW_DISC%"
:end
if not defined NSMBW_NO_PAUSE pause
exit /b %RESULT%
