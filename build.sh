#!/bin/sh
# Needs clang, lld and the mingw-w64 headers and libraries (Debian/Ubuntu: clang lld mingw-w64).
# clang is required: the code uses __try / __except.
set -e
cd "$(dirname "$0")"
clang -target x86_64-w64-mingw32 -O2 -fms-extensions -Wall -Wno-unused-const-variable -shared \
  -o AuraFarmVIng.dll src/AuraFarmVIng.c src/ma.c \
  third_party/minhook/src/buffer.c third_party/minhook/src/hook.c third_party/minhook/src/trampoline.c \
  third_party/minhook/src/hde/hde64.c \
  -Isrc -Ithird_party/minhook/include -Ithird_party/miniaudio -static -fuse-ld=lld -Wl,--no-insert-timestamp -s -lole32 -luser32 -lgdi32
