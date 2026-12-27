#!/bin/sh
# Installs what it takes to build the Windows DLL on Ubuntu 24.04: clang-cl, lld-link, and Microsoft's C++ headers and
# libraries. Run as root. Running it means accepting Microsoft's licence for those files:
# https://go.microsoft.com/fwlink/?LinkId=2086102
#   tools/setup-linux-toolchain.sh [folder for Microsoft's files, /opt/xwin by default]
set -e
SYSROOT=${1:-/opt/xwin}
VERSION=0.10.0
SHA256=d870eb4b2f390878af6da1ccd3cf321d22fcb72720984853b4be732ae597fc88
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq clang-20 clang-tools-20 lld-20 llvm-20 ninja-build cmake curl git

[ -d "$SYSROOT/VC" ] && exit 0
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
curl -sfL --retry 3 -o "$WORK/xwin.tar.gz" "https://github.com/Jake-Shadle/xwin/releases/download/$VERSION/xwin-$VERSION-x86_64-unknown-linux-musl.tar.gz"
echo "$SHA256  $WORK/xwin.tar.gz" | sha256sum -c -
tar xzf "$WORK/xwin.tar.gz" -C "$WORK" --strip-components=1
"$WORK/xwin" --accept-license --arch x86_64 --http-retry 10 --cache-dir "$WORK/cache" splat --output "$SYSROOT" --use-winsysroot-style --preserve-ms-arch-notation
