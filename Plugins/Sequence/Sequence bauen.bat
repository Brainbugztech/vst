@echo off
setlocal
rem Baut nur "Brainbugz Sequence" (VST3) und legt es nach G:\Claude Ordner\Builds\Brainbugz-Sequence-VST3

set "CMAKE=cmake"
where cmake >nul 2>nul || set "CMAKE=C:\Users\Hoxxi\AppData\Local\Microsoft\WinGet\Packages\Kitware.CMake_Microsoft.Winget.Source_8wekyb3d8bbwe\cmake-4.4.4-windows-x86_64\bin\cmake.exe"

cd /d C:\BrainBugz\BrainBugz
echo === CMake einrichten ===
rem eigener Build-Ordner, damit die anderen Plugins und TTS (onnxruntime) unberuehrt bleiben
"%CMAKE%" -S . -B build-sequence -G "Visual Studio 17 2022" -A x64 -DCMAKE_GENERATOR_INSTANCE=G:/Tools/VSBuildTools -DJUCE_PATH=C:/BrainBugz/JUCE-8.0.9 -DBB_BUILD_TTS=OFF > "%TEMP%\sequence_cmake.log" 2>&1
set "CFGERR=%errorlevel%"
type "%TEMP%\sequence_cmake.log"
if not "%CFGERR%"=="0" goto fehler
echo.
findstr /C:"Sequence: MIT Lizenzsystem" "%TEMP%\sequence_cmake.log" >nul
if errorlevel 1 (
  echo !!! ACHTUNG: Sequence wird OHNE Lizenzsystem gebaut ^(bb_center_keys.h fehlt oder ist leer^) !!!
) else (
  echo === Lizenzsystem: AN ===
)

echo === Sequence bauen (Release) ===
"%CMAKE%" --build build-sequence --config Release --target BrainbugzSequence_VST3
if errorlevel 1 goto fehler

set "SRC=C:\BrainBugz\BrainBugz\build-sequence\Plugins\Sequence\BrainbugzSequence_artefacts\Release\VST3\Brainbugz Sequence.vst3"
set "DST=G:\Claude Ordner\Builds\Brainbugz-Sequence-VST3\Brainbugz Sequence.vst3"
robocopy "%SRC%" "%DST%" /E /NFL /NDL /NJH /NJS >nul
if %errorlevel% GEQ 8 goto fehler

echo.
echo FERTIG: "%DST%"
echo Jetzt in deinen VST3-Ordner kopieren und in Ableton neu scannen.
explorer "G:\Claude Ordner\Builds\Brainbugz-Sequence-VST3"
pause
exit /b 0

:fehler
echo.
echo BUILD FEHLGESCHLAGEN - bitte die Meldungen oben an Claude schicken.
pause
exit /b 1
