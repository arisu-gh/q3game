@echo off
rem Builds the whole game into build\Release. Needs CMake and Visual Studio (C++ workload).
cd /d "%~dp0"
cmake -S . -B build || exit /b 1
cmake --build build --config Release --parallel || exit /b 1
echo.
echo Done. Run the game: build\Release\play-hardline.exe
