@echo off
setlocal
chcp 65001 >nul
title Porchlight
cd /d "%~dp0" || exit /b 1
if exist "program\porchlight.exe" goto bundled
if not exist "program\setup.py" goto missing
py -3 -c "import sys; sys.exit(sys.version_info < (3, 9))" >nul 2>nul && goto launcher
python -c "import sys; sys.exit(sys.version_info < (3, 9))" >nul 2>nul && goto python
echo Porchlight needs Python 3.9 or newer. Get Python from python.org, then try again.
goto failed
:missing
echo Setup is missing. Extract the entire Windows or Python download and try again.
:failed
pause
exit /b 1
:bundled
"program\porchlight.exe"
goto end
:launcher
py -3 "program\setup.py"
goto end
:python
python "program\setup.py"
:end
set "result=%errorlevel%"
echo.
pause
exit /b %result%
