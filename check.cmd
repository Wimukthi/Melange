@echo off
rem check.cmd sparse|sim|analysis|sch|logic|ui|app|all [test name filter]     Read-only.
setlocal
cd /d "%~dp0"
rem The build output stays off this folder (OneDrive, failing drive E:).  Set MELANGE_BUILD to put it elsewhere.
if not defined MELANGE_BUILD set "MELANGE_BUILD=C:\QwenProjects\Melange-build"
set "B=%MELANGE_BUILD%"
if not exist "%B%" mkdir "%B%"
py -3 -I tools\lint.py || exit /b 1
if not defined VSCMD_VER call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
set NINJA_STATUS=
if not exist "%B%\build.ninja" cmake -S . -B "%B%" -G Ninja -DCMAKE_BUILD_TYPE=Release >"%B%\configure.log" 2>&1 || (type "%B%\configure.log" & exit /b 1)
if /i "%~1"=="sparse" goto sparse
if /i "%~1"=="sim" goto sim
if /i "%~1"=="analysis" goto analysis
if /i "%~1"=="sch" goto sch
if /i "%~1"=="logic" goto logic
if /i "%~1"=="ui" goto ui
if /i "%~1"=="app" goto app
if /i "%~1"=="all" goto all
echo use: check.cmd sparse^|sim^|analysis^|sch^|logic^|ui^|app^|all
exit /b 2
:sparse
cmake -S . -B "%B%" >"%B%\configure.log" 2>&1 || (type "%B%\configure.log" & exit /b 1)
cmake --build "%B%" --target sparse_tests -- -k 3 --quiet || exit /b 1
"%B%\sparse_tests.exe" %2
exit /b %errorlevel%
:sim
cmake --build "%B%" --target sim_tests -- -k 3 --quiet || exit /b 1
"%B%\sim_tests.exe" %2
exit /b %errorlevel%
:analysis
cmake --build "%B%" --target analysis_tests -- -k 3 --quiet || exit /b 1
"%B%\analysis_tests.exe" %2
exit /b %errorlevel%
:sch
cmake --build "%B%" --target sch_tests -- -k 3 --quiet || exit /b 1
"%B%\sch_tests.exe" %2
exit /b %errorlevel%
:logic
cmake --build "%B%" --target app_tests -- -k 3 --quiet || exit /b 1
"%B%\app_tests.exe" %2
exit /b %errorlevel%
:ui
cmake -S . -B "%B%" >"%B%\configure.log" 2>&1 || (type "%B%\configure.log" & exit /b 1)
cmake --build "%B%" --target ui_tests -- -k 3 --quiet || exit /b 1
"%B%\ui_tests.exe" %2
exit /b %errorlevel%
:app
cmake --build "%B%" --target Melange -- -k 3 --quiet || exit /b 1
py -3 -I tools\shots.py
exit /b %errorlevel%
:all
call :sparse || exit /b 1
call :sim || exit /b 1
call :analysis || exit /b 1
call :sch || exit /b 1
call :logic || exit /b 1
call :ui || exit /b 1
call :app || exit /b 1
exit /b 0
