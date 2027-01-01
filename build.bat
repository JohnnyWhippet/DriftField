@echo off
rem Needs: Visual Studio (with "Desktop development with C++") and Git.
rem Run this from the "x64 Native Tools Command Prompt for VS".
cd /d "%~dp0"
cmake -S . -B build -A x64 || exit /b 1
cmake --build build --config Release --parallel || exit /b 1
echo.
echo Built: %~dp0build\Driftfield_artefacts\Release\VST3\Driftfield.vst3
echo Copy that whole folder to "C:\Program Files\Common Files\VST3" (needs admin).
