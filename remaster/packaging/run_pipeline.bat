@echo off
setlocal EnableExtensions
if "%~1"=="" goto usage
if "%~2"=="" goto usage
set "ROOT=%~dp0"
set "VENV=%ROOT%venv"
if not exist "%VENV%\Scripts\python.exe" (
  py -3-64 -m venv "%VENV%" || exit /b 1
  "%VENV%\Scripts\python.exe" -m pip install --upgrade pip numpy pillow || exit /b 1
)
"%VENV%\Scripts\python.exe" -c "import struct,sys; raise SystemExit('Python 3.10+ 64-bit is required' if sys.version_info < (3,10) or struct.calcsize('P') != 8 else 0)" || exit /b 1
set "PYTHONPATH=%ROOT%sapipe;%ROOT%satools;%ROOT%satex;%ROOT%samesh;%ROOT%saseams;%ROOT%saanim"
"%VENV%\Scripts\python.exe" -m sapipe build --game "%~1" --out "%~2" %3 %4 %5 %6 %7 %8 %9
exit /b %ERRORLEVEL%
:usage
echo Usage: %~nx0 GAME_DIR OUT_DIR [additional sapipe build options]
exit /b 2
