#!/bin/bash
# HIGHALYZER by PSYTOHIGH – Installation auf dem Mac
cd "$(dirname "$0")"
VST="$HOME/Library/Audio/Plug-Ins/VST3"
AU="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST" "$AU"
rm -rf "$VST/Highalyzer.vst3" "$AU/Highalyzer.component"
cp -R "Highalyzer.vst3" "$VST/"
cp -R "Highalyzer.component" "$AU/"
xattr -dr com.apple.quarantine "$VST/Highalyzer.vst3" "$AU/Highalyzer.component" 2>/dev/null
killall -9 AudioComponentRegistrar 2>/dev/null
echo ""
echo "FERTIG! Highalyzer ist installiert:"
echo "  VST3: $VST/Highalyzer.vst3"
echo "  AU:   $AU/Highalyzer.component"
echo "Ableton neu starten (bzw. Plug-Ins neu scannen)."
echo ""
read -n 1 -s -r -p "Taste druecken zum Schliessen ..."
