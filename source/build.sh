#!/usr/bin/env sh
# Builds MouseFly.dll with Zig (https://ziglang.org, tested with 0.17.1).
zig cc -target x86_64-windows-gnu -shared -O2 -s -o MouseFly.dll mousefly.c -luser32
