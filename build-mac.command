#!/bin/bash
# Double-click on a Mac. Builds Nightroot (VST3 and AU) and puts it in your own plug-in folders.
set -e
cd "$(dirname "$0")"
command -v cmake >/dev/null || { echo "CMake is missing. Install it from cmake.org or with: brew install cmake"; read -r -p "Press Return to close."; exit 1; }
xcrun --find clang++ >/dev/null 2>&1 || { echo "Apple's compiler is missing. Install Xcode from the App Store, open it once, then run this again."; read -r -p "Press Return to close."; exit 1; }
cmake -S . -B build-mac -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=$(uname -m)" -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
cmake --build build-mac --config Release --target Nightroot_VST3 Nightroot_AU EngineTests -j "$(sysctl -n hw.ncpu)"
build-mac/EngineTests
A=build-mac/Nightroot_artefacts/Release
V="$HOME/Library/Audio/Plug-Ins/VST3"; C="$HOME/Library/Audio/Plug-Ins/Components"; mkdir -p "$V" "$C"
codesign --force --sign - "$A/VST3/Nightroot.vst3"; codesign --force --sign - "$A/AU/Nightroot.component"
ditto "$A/VST3/Nightroot.vst3" "$V/Nightroot.vst3"; ditto "$A/AU/Nightroot.component" "$C/Nightroot.component"
killall -9 AudioComponentRegistrar 2>/dev/null || true
echo; echo "Done. Rescan plug-ins in your DAW and look for Nightroot under instruments."
read -r -p "Press Return to close."
