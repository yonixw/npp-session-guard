# The one place the version is set: About menu and file properties both use it.
VERSION = 1.0.1

comma := ,
RCDEFS = -DVERSION_DOTS=$(VERSION) -DVERSION_COMMAS=$(subst .,$(comma),$(VERSION)),0
FLAGS = -std=c++17 -O2 -Wall -Wextra -Wno-cast-function-type -municode -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0601 \
        '-DVERSION=L"$(VERSION)"' -shared -static -s -Wl,--kill-at -Wl,--dynamicbase -Wl,--nxcompat
LIBS  = -lcomctl32 -lshell32 -lshlwapi -lgdi32
SRC   = src/SessionGuard.cpp src/npp.h src/version.rc Makefile

all: dist/x86/SessionGuard/SessionGuard.dll dist/x64/SessionGuard/SessionGuard.dll

dist/x86/SessionGuard/SessionGuard.dll: TOOL = i686-w64-mingw32
dist/x64/SessionGuard/SessionGuard.dll: TOOL = x86_64-w64-mingw32
dist/%/SessionGuard/SessionGuard.dll: $(SRC)
	mkdir -p $(@D)
	$(TOOL)-windres $(RCDEFS) src/version.rc $*.res.o
	$(TOOL)-g++-win32 $(FLAGS) -o $@ src/SessionGuard.cpp $*.res.o $(LIBS)
