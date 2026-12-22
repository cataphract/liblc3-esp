#!/bin/sh
# Builds qemu-riscv32 (user mode, with plugin support) and installs it with the plugin header in PREFIX:
#   sh test/qemu/build_qemu.sh [PREFIX]      default: ~/.cache/liblc3-esp-qemu
# Needs curl, gcc, ninja, make, flex, bison, pkg-config, python3-venv and libglib2.0-dev. Distribution packages of QEMU
# are built without plugins. Does nothing if PREFIX already has it.
set -e
VERSION=10.0.0
SHA256=22c075601fdcf8c7b2671a839ebdcef1d4f2973eb6735254fd2e1bd0f30b3896
PREFIX="${1:-$HOME/.cache/liblc3-esp-qemu}"
[ -x "$PREFIX/qemu-riscv32" ] && [ -f "$PREFIX/qemu-plugin.h" ] && exit 0
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
curl -fsSL "https://download.qemu.org/qemu-$VERSION.tar.xz" -o "$TMP/qemu.tar.xz"
echo "$SHA256  $TMP/qemu.tar.xz" | sha256sum -c -
tar xJf "$TMP/qemu.tar.xz" -C "$TMP"
mkdir "$TMP/build"
cd "$TMP/build"
"../qemu-$VERSION/configure" --target-list=riscv32-linux-user --enable-plugins --disable-docs --disable-system \
    --disable-tools --disable-werror
ninja qemu-riscv32
mkdir -p "$PREFIX"
cp qemu-riscv32 "../qemu-$VERSION/include/qemu/qemu-plugin.h" "$PREFIX/"
