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
set "SUITE=--foundry"
set "QUIET="
for %%I in ("%~1" "%~2") do (
  if /i "%%~I"=="--quiet" set "QUIET=1"
  if /i "%%~I"=="--classic" set "SUITE="
  if /i "%%~I"=="--cities" set "SUITE=--cities"
)
echo Far Tide - 1920 x 1080, High, 480 measured frames per view, %SUITE%
echo The game runs in a hidden window. Save files are left untouched.
echo Results will stay on this computer in "%OUT%\run.log".
"%GAME%" --benchmark %SUITE% --width 1920 --height 1080 --quality 2 --frames 480 --timings
set "RESULT=%ERRORLEVEL%"
if exist "run.log" type "run.log"
popd
if not "%RESULT%"=="0" goto fail
if not exist "%OUT%\run.log" goto fail
if not exist "%OUT%\frames.csv" goto fail
echo.
if "%SUITE%"=="--cities" goto cities
if defined SUITE goto suite
echo 0 Harbour / 1 Water / 3 Drone / 5 Wormhole / 7 Ridge / 8 Night sea / 14 Red Plain
echo 22 Snow / 26 Tidal wave / 30 Passage / 33 Sun / 35 Saturn / 38 Relativistic cruise
echo 39 Earth / 41 Planetary chart / 42 HYG chart / 48 Solar inspector
echo 68 Earth-Moon chart / 70 Lunar approach / 83 Harbour at night / 85 Alpine night
goto summary
:cities
echo Cities: two drives, streamed flyovers, shopfronts, intersections,
echo three assisted drives, aerial traffic, body damage and a rear-end impact.
echo 1626 stresses one body update per frame. 1627 records a single hit.
goto summary
:suite
echo Orbital Foundry: launch and entry, map zoom, flight deck, rover, workshop,
echo car and quadrotor, tidal sea, skis, wormhole, orbital manoeuvres and Moon.
echo For street traffic and vehicle impacts use Benchmark.cmd --cities
echo For the older 21 scenes use Benchmark.cmd --classic
:summary
echo See the "fps", "wall99_ms", "gpu95_ms" and "frames_over_16_67ms" columns.
echo Summary and timings saved to "%OUT%\run.log" and "%OUT%\frames.csv".
if not defined QUIET pause
exit /b 0
:fail
echo The benchmark did not finish. Check the game folder and the OpenGL driver.
if not defined QUIET pause
exit /b 1
