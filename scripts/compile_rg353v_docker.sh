#!/bin/bash
set -e

echo "========================================================================"
echo " Building Duffer Pro for Anbernic RG-353V (Ubuntu 20.04 / GLIBC 2.31 / ARM64)"
echo "========================================================================"

WS_DIR="/workspace/Duffer"
DIST_DIR="$WS_DIR/dist_rg353v/ports/Duffer"
TMP_OBJ_DIR="/tmp/duffer_rg353v_objs"

mkdir -p "$TMP_OBJ_DIR"
mkdir -p "$DIST_DIR/libs"

CC="aarch64-linux-gnu-gcc"
CXX="aarch64-linux-gnu-g++"
CFLAGS="-O3 -std=c99 -D_GNU_SOURCE -I$WS_DIR/src -I/usr/include/SDL2"
CXXFLAGS="-O3 -std=c++14 -fno-exceptions -fno-rtti -D_GNU_SOURCE -I$WS_DIR/src -I/usr/include/SDL2"

SRCS=(
    "src/main.c"
    "src/golf_core.c"
    "src/golf_save.c"
    "src/sim_sprites.c"
    "src/ui_font.c"
    "src/gpu_render.c"
    "src/links3d_render.c"
    "src/golf_audio.c"
)

CXX_SRCS=(
    "src/gl_ultra.cpp"
    "src/dsp_audio.cpp"
    "src/char_anim.cpp"
)

echo "[1/2] Compiling C99 + C++14 sources in parallel for aarch64..."
rm -f "$TMP_OBJ_DIR"/*.o
OBJS=()
for src in "${SRCS[@]}"; do
    obj="$TMP_OBJ_DIR/$(basename "${src%.c}.o")"
    echo "  -> Compiling $src..."
    $CC -c $CFLAGS "$WS_DIR/$src" -o "$obj" &
    OBJS+=("$obj")
done
for src in "${CXX_SRCS[@]}"; do
    obj="$TMP_OBJ_DIR/$(basename "${src%.cpp}.o")"
    echo "  -> Compiling $src..."
    $CXX -c $CXXFLAGS "$WS_DIR/$src" -o "$obj" &
    OBJS+=("$obj")
done
wait

echo "[2/2] Linking Duffer.aarch64 with custom KMSDRM SDL2..."
$CXX -O3 "${OBJS[@]}" \
    "$DIST_DIR/libs/libSDL2-2.0.so.0" \
    -L"$DIST_DIR/libs" -L/usr/lib/aarch64-linux-gnu \
    -lpthread -lm -ldl \
    -static-libstdc++ -static-libgcc \
    -Wl,-rpath,'$ORIGIN:$ORIGIN/libs' \
    -o "/tmp/Duffer.aarch64"

echo "Stripping debug symbols..."
aarch64-linux-gnu-strip --strip-all "/tmp/Duffer.aarch64"
cp -f "/tmp/Duffer.aarch64" "$DIST_DIR/Duffer.aarch64"
chmod +x "$DIST_DIR/Duffer.aarch64"

echo "========================================================================"
echo " SUCCESS: Duffer.aarch64 built successfully!"
ls -lh "$DIST_DIR/Duffer.aarch64"
echo "========================================================================"

