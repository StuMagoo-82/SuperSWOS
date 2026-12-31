#!/bin/bash
# build.sh -- SuperSWOS.app and its zip, on a Mac (GitHub's: .github/workflows/mac.yml). From OpenSWOS's own
# `make macos-app`; the name, the id and the icon are SuperSWOS's, so that it never takes OpenSWOS's place.
set -euo pipefail
cd "$(dirname "$0")/../../.."
SDL=2.32.10
SDL_SHA=4a7ac31640d70214e848f994be8a12849c0f97918a7e6c2e27a40036166d1a7f
V=$(sed -n 's/^#define PROJECT_SHOWN_VERSION *"\([^"]*\)".*/\1/p' include/project_identity.h)     # 1.0, or 1.1 BETA 2
NUM=${V%% *}; BETA=; case "$V" in *BETA*) BETA=${V##* };; esac
NAME="SuperSWOS-$NUM${BETA:+-beta$BETA}-Mac-test"
FW="$HOME/Library/Frameworks"
if [ ! -d "$FW/SDL2.framework" ] && [ ! -d /Library/Frameworks/SDL2.framework ]; then
    T=$(mktemp -d)
    curl -fsSL --retry 3 -o "$T/sdl.dmg" "https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL2-$SDL.dmg"
    echo "$SDL_SHA  $T/sdl.dmg" | shasum -a 256 -c -
    hdiutil attach -quiet -nobrowse -readonly -mountpoint "$T/m" "$T/sdl.dmg"
    mkdir -p "$FW"; cp -R "$T/m/SDL2.framework" "$FW/"
    hdiutil detach -quiet "$T/m"
fi
chmod +x scripts/*.sh        # (files sent through GitHub's page can lose it)
export MAKEFLAGS="-j$(sysctl -n hw.ncpu)"
make macos-app NETPLAY=0 SWOS_TEST_RULES=0 SWOS_SAVE_FORMAT_JSON_VERIFY=0

rm -rf dist/SuperSWOS.app "dist/$NAME" "dist/$NAME.zip"; mkdir -p "dist/$NAME"
APP="dist/SuperSWOS.app"; mv bin/SWOS.app "$APP"
P="$APP/Contents/Info.plist"
plutil -replace CFBundleName               -string SuperSWOS "$P"
plutil -replace CFBundleDisplayName        -string SuperSWOS "$P"
plutil -replace CFBundleIdentifier         -string com.stumagoogames.superswos "$P"
plutil -replace CFBundleShortVersionString -string "$NUM" "$P"
plutil -replace CFBundleVersion            -string "$NUM.${BETA:-100}" "$P"          # (a finished version counts above its betas)
cp packaging/superswos/macos/SuperSWOS.icns "$APP/Contents/Resources/SWOS.icns"
cp LICENSE "$APP/Contents/Resources/LICENSE.txt"
strip -S "$APP/Contents/MacOS/SWOS"
lipo "$APP/Contents/MacOS/SWOS" -verify_arch arm64 x86_64
# Nothing of the original game, no key and no save may be in it.
if find "$APP" \( -iname "login.key" -o -iname "ASSETS.ini" -o -iname "*.CAR" -o -iname "SuperSWOS.ini" \) | grep .; then
    echo "private files in the app"; exit 1
fi
xattr -cr "$APP"
# Signed for nobody ("ad hoc"): an Apple Silicon Mac starts nothing unsigned. Not notarized: READ ME FIRST says how to open it.
codesign --force --sign - "$APP/Contents/Frameworks/SDL2.framework"
codesign --force --sign - "$APP"
codesign --verify --deep --strict "$APP"

ditto "$APP" "dist/$NAME/SuperSWOS.app"
cp LICENSE "dist/$NAME/LICENSE.txt"; cp "packaging/superswos/macos/READ ME FIRST.txt" "packaging/superswos/MODS GUIDE.txt" "packaging/superswos/FONT LICENCE.txt" "dist/$NAME/"
printf 'The complete source of this version:\nhttps://github.com/%s/tree/%s\n' "${GITHUB_REPOSITORY:-StuMagoo-82/SuperSWOS}" "$(git rev-parse HEAD)" > "dist/$NAME/SOURCE CODE.txt"
ditto -c -k --keepParent "dist/$NAME" "dist/$NAME.zip"       # (ditto keeps the framework's links)
ls -l "dist/$NAME.zip"
