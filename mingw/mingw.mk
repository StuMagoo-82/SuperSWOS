# mingw.mk -- a native Windows build of this fork with MinGW (32-bit), no Cygwin needed:
#   make -f mingw/mingw.mk            in an MSYS2 MINGW32 shell
#   mingw/cross-build.sh              from Linux
# OpenSWOS's own files are not changed for it: everything is here and in mingw/include.
# Offline: this is a career mod, its players never go to the online server.
NETPLAY := 0
include Makefile

CFLAGS  += -Imingw/include -include mingw_compat.h
# (files as they are, no CR LF translation, as Cygwin opens them; one exe + SDL2.dll to ship)
LDLIBS  += $(shell $(CC) -print-file-name=binmode.o) -static-libgcc -static-libstdc++ -Wl,-Bstatic -lstdc++ -lpthread -Wl,-Bdynamic

$(OBJDIR)/league_phase.o: CFLAGS += -DCOMPAT_LEAGUE_PHASE=1
# (the phone's Wi-Fi copy needs Unix sockets and only phones use it: its empty version)
$(OBJDIR)/phone_fetch.o: CFLAGS += -DSWOS_WASM_BUILD=1
