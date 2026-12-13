#!/bin/sh
# Build ps5switch.elf with the PS5 payload SDK.
set -e
SDK=${PS5_PAYLOAD_SDK:-/opt/ps5-payload-sdk}
CC=$SDK/bin/prospero-clang
[ -x "$CC" ] || { echo "prospero-clang not found; set PS5_PAYLOAD_SDK" >&2; exit 1; }
$CC -Wall -Wextra -O2 -o ps5switch.elf src/ps5switch.c \
    -lkernel_sys -lSceSystemService -lSceUserService
echo "built ps5switch.elf"
