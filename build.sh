#!/bin/sh
# Builds the Windows x64 plugins with zig (pip install ziglang). Output: build/*.asi
set -e
cd "$(dirname "$0")"
mkdir -p build
python3 -m ziglang c++ -target x86_64-windows-gnu -shared -O2 -std=c++17 -fno-exceptions -fno-rtti \
  -Ithird_party/vise -o build/anything_goes_probe.asi plugin/probe/anything_goes_probe.cpp
echo "built build/anything_goes_probe.asi"
