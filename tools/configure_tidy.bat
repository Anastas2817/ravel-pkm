@echo off
rem Configure the auxiliary MSVC/Ninja build used only by clang-tidy.
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >NUL
if errorlevel 1 exit /b 1
"C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" -S . -B build-tidy -G Ninja -DCMAKE_BUILD_TYPE=Debug -DRAVEL_BUILD_UI=OFF -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
