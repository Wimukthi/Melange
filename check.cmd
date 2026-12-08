@echo off
rem check.cmd sim|sch|app|all [test name filter]     Read-only.
setlocal
cd /d "%~dp0"
py -3 -I tools\lint.py || exit /b 1
if not defined VSCMD_VER call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
set NINJA_STATUS=
if not exist build\build.ninja cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release >build-configure.log 2>&1 || (type build-configure.log & exit /b 1)
if /i "%~1"=="sim" goto sim
if /i "%~1"=="sch" goto sch
if /i "%~1"=="logic" goto logic
if /i "%~1"=="ui" goto ui
if /i "%~1"=="app" goto app
if /i "%~1"=="all" goto all
echo use: check.cmd sim^|sch^|logic^|ui^|app^|all
exit /b 2
:sim
cmake --build build --target sim_tests -- -k 3 --quiet || exit /b 1
build\sim_tests.exe %2
exit /b %errorlevel%
:sch
cmake --build build --target sch_tests -- -k 3 --quiet || exit /b 1
build\sch_tests.exe %2
exit /b %errorlevel%
:logic
cmake --build build --target app_tests -- -k 3 --quiet || exit /b 1
build\app_tests.exe %2
exit /b %errorlevel%
:ui
cmake -S . -B build >build-configure.log 2>&1 || (type build-configure.log & exit /b 1)
cmake --build build --target ui_tests -- -k 3 --quiet || exit /b 1
build\ui_tests.exe %2
exit /b %errorlevel%
:app
cmake --build build --target OhmBench -- -k 3 --quiet || exit /b 1
py -3 -I tools\shots.py
exit /b %errorlevel%
:all
call :sim || exit /b 1
call :sch || exit /b 1
call :logic || exit /b 1
call :ui || exit /b 1
call :app || exit /b 1
exit /b 0
