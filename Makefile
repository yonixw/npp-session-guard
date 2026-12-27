FLAGS = -std=c++17 -O2 -Wall -Wextra -Wno-cast-function-type -municode -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0601 \
        -shared -static -s -Wl,--kill-at -Wl,--dynamicbase -Wl,--nxcompat
LIBS  = -lcomctl32 -lshell32 -lshlwapi -lgdi32

all: dist/x86/SessionGuard/SessionGuard.dll dist/x64/SessionGuard/SessionGuard.dll

dist/x86/SessionGuard/SessionGuard.dll: src/SessionGuard.cpp src/npp.h
	mkdir -p $(@D) && i686-w64-mingw32-g++-win32 $(FLAGS) -o $@ $< $(LIBS)

dist/x64/SessionGuard/SessionGuard.dll: src/SessionGuard.cpp src/npp.h
	mkdir -p $(@D) && x86_64-w64-mingw32-g++-win32 $(FLAGS) -o $@ $< $(LIBS)
