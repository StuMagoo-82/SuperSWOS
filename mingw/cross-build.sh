#!/bin/bash
# Windows build from Linux: needs gcc-mingw-w64-i686, g++-mingw-w64-i686 and SDL2's mingw
# development files (SDL2_MINGW = its i686-w64-mingw32 folder).
set -e
cd "$(dirname "$0")/.."
: "${SDL2_MINGW:?set SDL2_MINGW to SDL2-devel-*-mingw/i686-w64-mingw32}"
T=i686-w64-mingw32
exec make -f mingw/mingw.mk CC=$T-gcc CXX=$T-g++ WINDRES=$T-windres BUILD_OS=windows \
    UNAME_S=MINGW32_NT UNAME_M=i686 \
    SDL2_CFLAGS="-I$SDL2_MINGW/include -I$SDL2_MINGW/include/SDL2 -Dmain=SDL_main" \
    SDL2_LIBS="-L$SDL2_MINGW/lib -lmingw32 -lSDL2main -lSDL2 -mwindows" "$@"
