#!/bin/bash
set -e

# ==============================================================================
# Duffer Pro - Anbernic RG-353V Automated Build & Package
# Runs Ubuntu 20.04 Docker container (eo-rg353v-builder) targeting GLIBC 2.31
# ==============================================================================

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WS_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

echo "========================================================================"
echo " Building Duffer Pro for Anbernic RG-353V (ARM64 / RK3566 / GLIBC 2.31)"
echo " Workspace: $WS_DIR"
echo "========================================================================"

# 1. Run compilation inside eo-rg353v-builder docker container
echo "[1/3] Running ARM64 cross-compilation in eo-rg353v-builder container..."
docker run --rm \
    -v "$WS_DIR:/workspace/Duffer" \
    eo-rg353v-builder:latest \
    bash /workspace/Duffer/scripts/compile_rg353v_docker.sh

# 2. Verify ELF binary
echo "[2/3] Verifying Duffer.aarch64..."
BIN="$WS_DIR/dist_rg353v/ports/Duffer/Duffer.aarch64"
if [ ! -f "$BIN" ]; then
    echo "ERROR: $BIN was not built!"
    exit 1
fi

# 3. Copy audio/sprite assets and create release archives
echo "[3/3] Bundling assets and packaging Duffer-anbernic-rg353v.zip..."
mkdir -p "$WS_DIR/dist_rg353v/ports/Duffer/assets"
rm -rf "$WS_DIR/dist_rg353v/ports/Duffer/assets/audio" "$WS_DIR/dist_rg353v/ports/Duffer/assets/sprites"
cp -r "$WS_DIR/assets/audio" "$WS_DIR/dist_rg353v/ports/Duffer/assets/"
cp -r "$WS_DIR/assets/sprites" "$WS_DIR/dist_rg353v/ports/Duffer/assets/"
mkdir -p "$WS_DIR/release/anbernic"
cd "$WS_DIR/dist_rg353v"
rm -f "$WS_DIR/release/anbernic/Duffer-anbernic-rg353v.zip"
zip -r -q "$WS_DIR/release/anbernic/Duffer-anbernic-rg353v.zip" ports
cp -f "$WS_DIR/release/anbernic/Duffer-anbernic-rg353v.zip" "$WS_DIR/Duffer-anbernic-rg353v.zip"

echo "========================================================================"
echo " BUILD SUCCESSFUL!"
echo " Native RG-353V Package: $WS_DIR/Duffer-anbernic-rg353v.zip"
ls -lh "$WS_DIR/Duffer-anbernic-rg353v.zip"
echo "========================================================================"

