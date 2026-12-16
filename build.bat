@echo off
rem Builds the game (and runs the tests) on Windows with MinGW g++ - no CMake needed.
setlocal
if not exist out mkdir out

echo Building yugioh_ocg.exe ...
g++ -std=c++17 -O2 -Wall -Wextra -Iinclude src\*.cpp main.cpp -static -static-libgcc -static-libstdc++ -o out\yugioh_ocg.exe || goto :fail

echo Building deck_editor.exe ...
if not exist out\obj_de mkdir out\obj_de
windres tools\deck_editor.rc -O coff -o out\obj_de\res.o || goto :fail
g++ -std=c++17 -O2 -Iinclude src\*.cpp tools\deck_editor.cpp out\obj_de\res.o -mwindows -lcomctl32 -static -static-libgcc -static-libstdc++ -o out\deck_editor.exe || goto :fail

if /I "%~1"=="test" (
    for %%T in (summon movement battle chain regression database effects) do (
        echo Building + running test_%%T ...
        g++ -std=c++17 -Iinclude src\*.cpp test_%%T.cpp -o out\test_%%T.exe || goto :fail
        out\test_%%T.exe > nul || goto :fail
    )
    echo All tests passed.
)

echo.
echo Done. Run:  out\yugioh_ocg.exe   (game)   or   out\deck_editor.exe   (deck editor)
exit /b 0

:fail
echo BUILD OR TEST FAILED
exit /b 1
