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
echo Far Tide - 1920 x 1080, High, 21 views, 480 measured frames per view
echo The game runs in a hidden window. Save files are left untouched.
echo Results will stay on this computer in "%OUT%\run.log".
"%GAME%" --benchmark --width 1920 --height 1080 --quality 2 --frames 480 --timings
set "RESULT=%ERRORLEVEL%"
if exist "run.log" type "run.log"
popd
if not "%RESULT%"=="0" goto fail
if not exist "%OUT%\run.log" goto fail
if not exist "%OUT%\frames.csv" goto fail
echo.
echo 0 Harbour / 1 Water / 3 Drone / 5 Wormhole / 7 Ridge / 8 Night sea / 14 Red Plain
echo 22 Snow / 26 Tidal wave / 30 Passage / 33 Sun / 35 Saturn / 38 Relativistic cruise
echo 39 Earth / 41 Planetary chart / 42 HYG chart / 48 Solar inspector
echo 68 Earth-Moon chart / 70 Lunar approach / 83 Harbour at night / 85 Alpine night
echo See the "fps", "wall99_ms", "gpu95_ms" and "frames_over_16_67ms" columns.
echo Summary and timings saved to "%OUT%\run.log" and "%OUT%\frames.csv".
if /i not "%~1"=="--quiet" pause
exit /b 0
:fail
echo The benchmark did not finish. Check the game folder and the OpenGL driver.
if /i not "%~1"=="--quiet" pause
exit /b 1
