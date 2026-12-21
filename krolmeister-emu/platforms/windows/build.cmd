@echo off
rem Part of the Krolmeister Project (2019-2026).
rem
rem Builds the Windows client, or the build for tests, with Visual Studio Build Tools 2022 (its compiler, CMake and
rem Ninja).
rem
rem   build.cmd [VERSION]       the client for players: build-dirs\windows\dist\Krolmeister.exe
rem   build.cmd --test-tools    the build for tests (KROL_TEST_TOOLS): the test tools (krolassets, kroltouch, krolreplies, krolrun, krollua,
rem                             krolneo) and a client with the test aids, in build-dirs\windows\dist-tests (its objects in
rem                             build-tests); run through krolmeister-engine/tools/build_test_tools.py
rem
rem The flavor (DD-049) is MONO, both the emulation and NEO, unless KROL_FLAVOR says EMU (emulation alone) or NEO (NEO
rem alone); a flavor other than MONO builds in folders of its own, their names ending "-emu" or "-neo".
rem
rem build-dirs is at the top of the workspace, beside the repository folder: nothing a build makes stays inside the
rem repository. (KROL_BUILD_DIR and KROL_DIST_DIR, when set, name a build folder and an output folder of one's own,
rem so that two builders can build at once; unset, the folders are those above.)
setlocal
set HERE=%~dp0
for %%W in ("%HERE%..\..\..\..") do set OUTSIDE=%%~fW\build-dirs\windows
set KIND=client
set SWITCH=OFF
set BUILD=%OUTSIDE%\build
set DIST=%OUTSIDE%\dist
set VERSION=%1
if not "%1"=="--test-tools" goto kindset
set KIND=tests
set SWITCH=ON
set BUILD=%OUTSIDE%\build-tests
set DIST=%OUTSIDE%\dist-tests
set VERSION=%2
:kindset
set EMULATION=ON
set NEO=ON
if /i "%KROL_FLAVOR%"=="EMU" set NEO=OFF
if /i "%KROL_FLAVOR%"=="EMU" set BUILD=%BUILD%-emu
if /i "%KROL_FLAVOR%"=="EMU" set DIST=%DIST%-emu
if /i "%KROL_FLAVOR%"=="NEO" set EMULATION=OFF
if /i "%KROL_FLAVOR%"=="NEO" set BUILD=%BUILD%-neo
if /i "%KROL_FLAVOR%"=="NEO" set DIST=%DIST%-neo
if defined KROL_BUILD_DIR set BUILD=%KROL_BUILD_DIR%
if defined KROL_DIST_DIR set DIST=%KROL_DIST_DIR%
if "%VERSION%"=="" set VERSION=0.0.0
set TOOLS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools
rem (No bracketed block here: the brackets in "Program Files (x86)" would end it.)
if exist "%TOOLS%\VC\Auxiliary\Build\vcvars64.bat" goto found
echo Visual Studio Build Tools 2022 are not where they were looked for.
exit /b 2
:found
call "%TOOLS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 2
set CMAKEBIN=%TOOLS%\Common7\IDE\CommonExtensions\Microsoft\CMake
set PATH=%CMAKEBIN%\CMake\bin;%CMAKEBIN%\Ninja;%PATH%
cmake -S "%HERE%." -B "%BUILD%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DKROL_VERSION=%VERSION% -DKROL_TEST_TOOLS=%SWITCH% -DKROL_EMULATION=%EMULATION% -DKROL_NEO=%NEO% || exit /b 1
cmake --build "%BUILD%" || exit /b 1
if not exist "%DIST%" mkdir "%DIST%"
rem (A program in dist that is running cannot be replaced: the build then stops and says so, rather than leaving an
rem old one there for the tests to run. A flavor builds only its own tools.)
if "%KIND%"=="client" goto client
for %%P in (krolassets kroltouch krolreplies krolrun krollua krolneo) do if exist "%BUILD%\core\%%P.exe" copy /y "%BUILD%\core\%%P.exe" "%DIST%\" >nul || goto notcopied
:client
copy /y "%BUILD%\Krolmeister.exe" "%DIST%\" >nul || goto notcopied
echo built: %DIST%
endlocal
exit /b 0
:notcopied
echo not built: a program in %DIST% could not be replaced; it may still be running (a test or a replay).
endlocal
exit /b 3
