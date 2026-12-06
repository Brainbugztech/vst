@echo off
REM ==========================================================
REM  HIGHALYZER by PSYTOHIGH - VST3 lokal bauen (Windows)
REM  Benoetigt: Visual Studio 2022 (C++), CMake, Git
REM ==========================================================
cd /d "%~dp0"

echo [1/3] Projekt konfigurieren ...
cmake -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 goto fehler

echo [2/3] VST3 bauen (Release) ...
cmake --build build --config Release --target Highalyzer_VST3
if errorlevel 1 goto fehler

echo [3/3] Fertige VST3 nach "Fertig" kopieren ...
if not exist "Fertig" mkdir "Fertig"
xcopy /E /I /Y "build\Highalyzer_artefacts\Release\VST3\Highalyzer.vst3" "Fertig\Highalyzer.vst3" >nul

echo.
echo FERTIG: Fertig\Highalyzer.vst3
echo Diesen Ordner in den VST3-Ordner kopieren und in Ableton neu scannen.
pause
exit /b 0

:fehler
echo.
echo FEHLER beim Bauen - bitte die Meldung oben an Claude schicken.
pause
exit /b 1
