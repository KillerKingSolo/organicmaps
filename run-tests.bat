@echo off
rem Menu for the tests of pull requests 14634, 14635, 14636 and 14637. See README.md.
rem Usage: run-tests.bat [Organic Maps folder] [choice]
setlocal
title Organic Maps tests
set "REPO=%~1"
if not defined REPO set "REPO=%OM_REPO%"
if not defined REPO set /p "REPO=Folder of your Organic Maps checkout: "
if not exist "%REPO%\CMakePresets.json" (
  echo This is not an Organic Maps checkout: "%REPO%"
  if "%~2"=="" pause
  exit /b 1
)
for %%I in ("%REPO%") do set "REPO=%%~fI"
set "BUILD=%OM_BUILD%"
if not defined BUILD set "BUILD=%REPO%\build\release"
if defined QT_PATH set "PATH=%QT_PATH%\bin;%PATH%"
set "CHOICE=%~2"
if defined CHOICE goto run

:menu
echo.
echo   Checkout: %REPO%
echo.
echo   1  Lanes: unit tests                (pull request 14634)
echo   2  Translucent lines: GPU tests     (pull request 14635)
echo   3  Ramp penalty: unit tests         (pull request 14636)
echo   4  Second turn: unit test           (pull request 14637)
echo   5  Real routes: print all lanes     (needs maps)
echo   6  Route viewer: look at the routes (needs maps)
echo   0  Exit
echo.
set "CHOICE="
set /p "CHOICE=What do you want to run? "

:run
set "RESULT=0"
if "%CHOICE%"=="0" exit /b 0
if "%CHOICE%"=="1" call :test routing_tests "lanes_recommendation_tests|IsLeavingRoad" 14634
if "%CHOICE%"=="2" call :test drape_frontend_tests "translucent_line_gpu_test" 14635
if "%CHOICE%"=="3" call :test routing_tests "RampPenalty" 14636
if "%CHOICE%"=="4" call :test routing_tests "SecondTurnNotification_DependsOnSpeed" 14637
if "%CHOICE%"=="5" call :routes
if "%CHOICE%"=="6" call :viewer
if not "%~2"=="" exit /b %RESULT%
goto menu

:test
call :build %1 || exit /b 1
set "OUT=%BUILD%\test-output"
if not exist "%OUT%" mkdir "%OUT%"
"%BUILD%\%1.exe" "--data_path=%REPO%/data/" "--writable_path=%OUT%/" "--filter=%~2" > "%OUT%\%3.txt" 2>&1
set "RESULT=%ERRORLEVEL%"
findstr /b /c:"Running " "%OUT%\%3.txt" || goto notests
echo.
if "%RESULT%"=="0" (echo PASSED) else (findstr /c:" TEST(" "%OUT%\%3.txt" & echo FAILED)
echo Full output: %OUT%\%3.txt
exit /b

:notests
set "RESULT=1"
echo No tests ran. If this checkout is not on the pull request, run this in it:
echo   git fetch https://github.com/organicmaps/organicmaps pull/%3/head
echo   git switch --detach FETCH_HEAD
echo Otherwise see %OUT%\%3.txt
exit /b

:routes
call :maps || exit /b 1
call :build lane-viewer || exit /b 1
echo This takes about a minute for 90 routes. Windows of the viewer open and close by themselves.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0check-routes.ps1" -Viewer "%BUILD%\lane-viewer.exe" -Repo "%REPO%" -Maps "%MAPS%" -Routes "%~dp0routes-90.csv" -Out "%BUILD%\routes-output"
set "RESULT=%ERRORLEVEL%"
echo All turns with their lanes: %BUILD%\routes-output
exit /b

:viewer
call :maps || exit /b 1
call :build lane-viewer || exit /b 1
for %%I in ("%MAPS%\..") do set "USERDATA=%%~fI"
start "" "%BUILD%\lane-viewer.exe" "--resources=%REPO:\=/%/data/" "--user-data=%USERDATA:\=/%/" "--routes=%~dp0routes-90.csv" "--images=%REPO:\=/%/iphone/Maps/Resources/Images.xcassets"
exit /b

:maps
set "MAPS=%OM_MAPS%"
if not defined MAPS set /p "MAPS=Folder with the maps, named by their version, e.g. C:\maps\261110: "
if exist "%MAPS%\US_Nevada.mwm" exit /b 0
echo The maps are not in "%MAPS%". The list is in README.md.
set "RESULT=1"
exit /b 1

:build
if defined OM_NO_BUILD goto built
if not defined VSCMD_VER call :compiler
pushd "%REPO%"
if not exist "%BUILD%\lane-viewer.configured" (
  cmake --preset release -B "%BUILD%" -DBUILD_DEV_SANDBOX=OFF "-DCMAKE_PROJECT_omim_INCLUDE=%~dp0lane_viewer.cmake" && echo done> "%BUILD%\lane-viewer.configured"
)
cmake --build "%BUILD%" --target %1
set "BUILT=%ERRORLEVEL%"
popd
if not "%BUILT%"=="0" goto notbuilt
:built
if exist "%BUILD%\%1.exe" exit /b 0
:notbuilt
echo Could not build %1, see the messages above.
set "RESULT=1"
exit /b 1

:compiler
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -property installationPath`) do call "%%I\VC\Auxiliary\Build\vcvars64.bat" >nul
exit /b
