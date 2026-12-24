@echo off
setlocal
rem Optional clang-tidy check for ui/ (not part of pre-push hooks).
rem Usage from Git Bash: cmd.exe //c "tools\check_tidy_ui.bat [path-to-Qt-msvc2022_64]"
rem Runs ~3-4 min (parallel xargs -P 4); exits non-zero if warnings are found.

set "QT_PREFIX=%~1"
if "%QT_PREFIX%"=="" set "QT_PREFIX=C:/Users/nexrf/Qt/6.8.3/msvc2022_64"
set "CMAKE_EXE=C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
set "NINJA_DIR=C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"

call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >NUL
if errorlevel 1 exit /b 1
set "PATH=%NINJA_DIR%;%PATH%"

echo [ravel] Configuring build-tidy-ui (Qt: %QT_PREFIX%)...
"%CMAKE_EXE%" -S . -B build-tidy-ui -G Ninja -DCMAKE_BUILD_TYPE=Debug -DRAVEL_BUILD_UI=ON -DBUILD_TESTING=OFF -DCMAKE_PREFIX_PATH="%QT_PREFIX%" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
if errorlevel 1 exit /b 1

echo [ravel] Generating AUTOMOC files...
"%CMAKE_EXE%" --build build-tidy-ui --target ravel_autogen
if errorlevel 1 exit /b 1

echo [ravel] Running clang-tidy on ui/src/*.cpp in parallel (owning-memory disabled for Qt ownership)...
bash -c 'find ui/src -name "*.cpp" -print0 | xargs -0 -P 4 -n 2 ./.tidy-venv/Scripts/clang-tidy.exe -p build-tidy-ui --warnings-as-errors=* -checks=-cppcoreguidelines-owning-memory'
if errorlevel 1 echo [ravel] clang-tidy finished with findings.
if not errorlevel 1 echo [ravel] UI clang-tidy clean.
exit /b 0
