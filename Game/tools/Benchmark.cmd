@echo off
setlocal
set "GAME=%~dp0far_tide.exe"
if not exist "%GAME%" goto fail
if not defined LOCALAPPDATA goto fail
:choose
set "OUT=%LOCALAPPDATA%\Duffytec\Universe\Benchmarks\run-%RANDOM%-%RANDOM%"
if exist "%OUT%" goto choose
mkdir "%OUT%" || goto fail
pushd "%OUT%" || goto fail
echo Far Tide - 1920 x 1080, High, 7 views, 480 measured frames per view
echo The game runs in a hidden window. Save files are left untouched.
echo Results will stay on this computer in "%OUT%\run.log".
"%GAME%" --benchmark --width 1920 --height 1080 --quality 2 --frames 480
set "RESULT=%ERRORLEVEL%"
if exist "run.log" type "run.log"
popd
if not "%RESULT%"=="0" goto fail
if not exist "%OUT%\run.log" goto fail
echo.
echo 0 Harbour / 1 Water / 3 Drone / 5 Wormhole / 7 Beacon / 8 Night sea / 14 Red Plain
echo See the "fps", "wall99_ms", "gpu95_ms" and "frames_over_16_67ms" columns.
echo Results saved to "%OUT%\run.log".
if /i not "%~1"=="--quiet" pause
exit /b 0
:fail
echo The benchmark did not finish. Check the game folder and the OpenGL driver.
if /i not "%~1"=="--quiet" pause
exit /b 1
