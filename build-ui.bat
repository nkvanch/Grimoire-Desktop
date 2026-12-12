@echo off
rem Builds the Qt desktop window with Ninja and the Visual Studio C++ toolchain.
rem   build-ui.bat            configure + build into build-ui\
rem Qt 6.8.3 is expected at D:\Dev\Qt\6.8.3\msvc2022_64 (installed with aqtinstall) and Visual Studio 2022 Community in Program Files.
rem Set GRIMOIRE_QT or GRIMOIRE_VS before calling to use another place.
rem Set GRIMOIRE_DEBUG_HOOKS=1 before calling for a build that reads the GRIMOIRE_DEBUG_* screenshot switches (not one to hand to people).
rem Set GRIMOIRE_JSON_CHECKS=1 before calling for the three test programs only, in build-checks\, with the JSON library's unchecked misuse
rem made to throw (core\io\JsonChecks.h): a test run then names a read of a member that is not there. build-ui\ is left alone.
setlocal
set "VS=C:\Program Files\Microsoft Visual Studio\2022\Community"
if defined GRIMOIRE_VS set "VS=%GRIMOIRE_VS%"
set "QT=D:\Dev\Qt\6.8.3\msvc2022_64"
if defined GRIMOIRE_QT set "QT=%GRIMOIRE_QT%"
set "HOOKS=OFF"
if defined GRIMOIRE_DEBUG_HOOKS set "HOOKS=ON"
set "OUT=build-ui"
set "CHECKS=OFF"
set "TARGETS=grimoire_ui grimoire_tests grimoire_ui_tests grimoire_ui_app_tests"
if defined GRIMOIRE_JSON_CHECKS (
    set "OUT=build-checks"
    set "CHECKS=ON"
    set "TARGETS=grimoire_tests grimoire_ui_tests grimoire_ui_app_tests"
)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "CMAKEBIN=%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
set "NINJABIN=%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
set "PATH=%CMAKEBIN%;%NINJABIN%;%QT%\bin;%PATH%"
cd /d "%~dp0"
cmake -S . -B %OUT% -G Ninja -DCMAKE_BUILD_TYPE=Release -DGRIMOIRE_BUILD_UI=ON -DGRIMOIRE_DEBUG_HOOKS=%HOOKS% -DGRIMOIRE_JSON_CHECKS=%CHECKS% -DCMAKE_PREFIX_PATH="%QT%" || exit /b 1
cmake --build %OUT% --target %TARGETS% || exit /b 1
if defined GRIMOIRE_JSON_CHECKS (
    echo built: the three test programs with the JSON checks on, in %~dp0build-checks
    exit /b 0
)
rem copy the Qt libraries, plugins and QML modules next to the program, so it starts by double-click and not only with Qt's bin folder on the PATH
windeployqt --release --qmldir ui\qml --no-translations build-ui\ui\grimoire_ui.exe >nul || exit /b 1
echo.
echo built: %~dp0build-ui\ui\grimoire_ui.exe
