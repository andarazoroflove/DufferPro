# Duffer-Pro Makefile
# Hybrid C99 Core + C++14 Shader/DSP Presentation Layer supporting MinGW (Windows), Linux, macOS, and GBA

CC = gcc
CXX = g++
CFLAGS ?= -std=c99 -Wall -Wextra -O2
CXXFLAGS ?= -std=c++14 -fno-exceptions -fno-rtti -Wall -Wextra -O2

SRCS = src/golf_core.c src/golf_save.c src/sim_sprites.c src/ui_font.c src/gpu_render.c src/links3d_render.c src/golf_audio.c src/main.c
CXX_SRCS = src/gl_ultra.cpp src/dsp_audio.cpp src/char_anim.cpp
OBJS = src/golf_core.o src/golf_save.o src/sim_sprites.o src/ui_font.o src/gpu_render.o src/links3d_render.o src/golf_audio.o src/main.o src/gl_ultra.o src/dsp_audio.o src/char_anim.o

ifeq ($(OS),Windows_NT)
    TARGET = build/duffer.exe
    ifneq ($(wildcard vendor/SDL2/include/SDL2/SDL.h),)
        INCLUDES = -Isrc -Ivendor/SDL2/include
        LDFLAGS = -Lvendor/SDL2/lib -lmingw32 -lSDL2main -lSDL2 -static-libstdc++ -static-libgcc -mwindows
    else
        INCLUDES = -Isrc $(shell sdl2-config --cflags 2>nul)
        LDFLAGS = $(shell sdl2-config --libs 2>nul) -static-libstdc++ -static-libgcc -mwindows
    endif
else
    TARGET = build/duffer
    INCLUDES = -Isrc $(shell sdl2-config --cflags)
    LDFLAGS = $(shell sdl2-config --libs) -lm
endif

src/%.o: src/%.c
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

src/%.o: src/%.cpp
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

all: $(TARGET)

ifeq ($(OS),Windows_NT)
$(TARGET): $(OBJS)
	@if not exist build mkdir build
	$(CXX) $(OBJS) -o $(TARGET) $(LDFLAGS)
	@if exist vendor\SDL2\bin\SDL2.dll copy /Y vendor\SDL2\bin\SDL2.dll build\SDL2.dll >nul
	@copy /Y build\duffer.exe build\duffer_pro.exe >nul
	@echo Built targets: build/duffer.exe and build/duffer_pro.exe

clean:
	@if exist src\*.o del /Q /F src\*.o
	@if exist build\duffer.exe del /Q /F build\duffer.exe
	@if exist build\duffer_pro.exe del /Q /F build\duffer_pro.exe
	@if exist build\retrosimgolf.exe del /Q /F build\retrosimgolf.exe
else
$(TARGET): $(OBJS)
	@mkdir -p build
	$(CXX) $(OBJS) -o $(TARGET) $(LDFLAGS)
	@cp -f build/duffer build/duffer_pro 2>/dev/null || true
	@echo Built target: $(TARGET)

clean:
	@rm -f src/*.o build/duffer build/duffer.exe build/duffer_pro build/duffer_pro.exe build/retrosimgolf build/retrosimgolf.exe
endif

# GBA Bare-Metal ARM Toolchain
ifneq ($(wildcard C:/Users/adam/arm-toolchain/bin/arm-none-eabi-gcc.exe),)
    ARM_GCC ?= C:/Users/adam/arm-toolchain/bin/arm-none-eabi-gcc.exe
    ARM_OBJCOPY ?= C:/Users/adam/arm-toolchain/bin/arm-none-eabi-objcopy.exe
else
    ARM_GCC ?= arm-none-eabi-gcc
    ARM_OBJCOPY ?= arm-none-eabi-objcopy
endif

ifeq ($(OS),Windows_NT)
    GBAFIX = build/gbafix.exe
else
    GBAFIX = build/gbafix
endif

gba: $(GBAFIX)
ifeq ($(OS),Windows_NT)
	@if not exist build mkdir build
	"$(ARM_GCC)" -std=c99 -O2 -DGBA_BUILD -mcpu=arm7tdmi -mthumb-interwork -marm -ffreestanding -fno-builtin -fno-common -fno-exceptions -fno-asynchronous-unwind-tables -fno-unwind-tables -nostdlib -Isrc -Igba gba/crt0.s gba/gba_hw.c gba/gba_render.c gba/main_gba.c src/golf_core.c -T gba/gba.ld -o build/duffer_pro.elf -lgcc
	"$(ARM_OBJCOPY)" -O binary -S build/duffer_pro.elf build/duffer_pro.gba
	$(GBAFIX) build/duffer_pro.gba -p -t"DUFFER PRO" -cADFP -m01 -r0
	@echo Successfully built GBA ROM: build/duffer_pro.gba
else
	@mkdir -p build
	"$(ARM_GCC)" -std=c99 -O2 -DGBA_BUILD -mcpu=arm7tdmi -mthumb-interwork -marm -ffreestanding -fno-builtin -fno-common -fno-exceptions -fno-asynchronous-unwind-tables -fno-unwind-tables -nostdlib -Isrc -Igba gba/crt0.s gba/gba_hw.c gba/gba_render.c gba/main_gba.c src/golf_core.c -T gba/gba.ld -o build/duffer_pro.elf -lgcc
	"$(ARM_OBJCOPY)" -O binary -S build/duffer_pro.elf build/duffer_pro.gba
	$(GBAFIX) build/duffer_pro.gba -p -t"DUFFER PRO" -cADFP -m01 -r0
	@echo Successfully built GBA ROM: build/duffer_pro.gba
endif

$(GBAFIX): tools/gbafix.c
ifeq ($(OS),Windows_NT)
	@if not exist build mkdir build
	$(CC) -std=c99 -O2 tools/gbafix.c -o $(GBAFIX)
else
	@mkdir -p build
	$(CC) -std=c99 -O2 tools/gbafix.c -o $(GBAFIX)
endif

macos: mac
mac:
ifeq ($(OS),Windows_NT)
	wsl -u root -d Debian -- bash /mnt/c/Users/adam/code/Duffer/tools/build_macos.sh
else
	bash tools/build_macos.sh
endif

anbernic: rg353v
rg353v:
ifeq ($(OS),Windows_NT)
	wsl -u root -d Debian -- bash /mnt/c/Users/adam/code/Duffer/scripts/build_rg353v.sh
else
	bash scripts/build_rg353v.sh
endif

.PHONY: all clean gba mac macos anbernic rg353v
