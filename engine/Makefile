# CF3 engine (ClueFinders 3rd Grade). Build in WSL / Linux:
#   make headless   - test build: virtual clock, scripted input, PNG frames
#   make windows    - build/cf3.exe, a native 64-bit Windows program (mingw-w64)
#   make clean
CC ?= gcc
WIN_CC = x86_64-w64-mingw32-gcc
CFLAGS ?= -std=c11 -D_DEFAULT_SOURCE -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
CORE = src/common.c src/grp.c src/aseq.c src/png.c src/mps.c src/obj.c src/cls_ui.c src/cls_action.c src/cls_scene.c src/cls_anim.c src/cls_char.c src/cls_puzzle.c src/cls_tool.c src/cls_laptrap.c src/mg.c src/cls_mma1.c src/cls_mma2.c src/cls_mma3.c src/cls_ky1.c src/cls_ky2.c src/cls_ky3.c src/cls_ending.c src/dialog.c src/action.c src/world.c src/ttf.c src/snd.c src/smk.c src/main.c
HDRS = $(wildcard src/*.h)

all: headless windows

headless: build/cf3-headless
windows: build/cf3.exe

build/cf3-headless: $(CORE) src/plat_headless.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(CORE) src/plat_headless.c -lm

build/cf3.exe: $(CORE) src/plat_win32.c $(HDRS)
	@mkdir -p build
	$(WIN_CC) $(CFLAGS) -mwindows -static -o $@ $(CORE) src/plat_win32.c -lgdi32 -luser32 -lwinmm

clean:
	rm -rf build
