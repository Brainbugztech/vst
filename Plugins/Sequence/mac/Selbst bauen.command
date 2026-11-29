#!/bin/bash
# Baut Brainbugz Sequence direkt auf einem Mac (braucht Xcode oder die Command Line Tools + CMake).
#   xcode-select --install      (einmalig)
#   brew install cmake          (einmalig, oder CMake von cmake.org)
set -e
cd "$(dirname "$0")"
cmake -S . -B build -G Xcode
cmake --build build --config Release --target BrainbugzSequence_VST3 BrainbugzSequence_AU
OUT="$(pwd)/Ausgabe"
rm -rf "$OUT"; mkdir -p "$OUT"
cp -R "$(find build -type d -name 'Brainbugz Sequence.vst3' -path '*Release*' | head -1)" "$OUT/"
cp -R "$(find build -type d -name 'Brainbugz Sequence.component' -path '*Release*' | head -1)" "$OUT/"
codesign --force --deep --sign - "$OUT/Brainbugz Sequence.vst3" "$OUT/Brainbugz Sequence.component"
cp Installieren.command LIES_MICH.txt "$OUT/"
echo "Fertig: $OUT"
open "$OUT"
