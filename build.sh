#!/bin/sh
# Builds with zig (pip install ziglang). Output:
#   build/anything_goes.asi, build/AnythingGoes-<version>.zip   the mod
#   build/anything_goes_probe.asi                               the research build (never install both)
set -e
cd "$(dirname "$0")"
rm -rf build/package
mkdir -p build/package/plugins build/package/scripts
CXX="python3 -m ziglang c++ -target x86_64-windows-gnu -shared -O2 -std=c++17 -fno-exceptions -fno-rtti -Wall -Ithird_party/vise -Iplugin"
$CXX -s -o build/anything_goes.asi plugin/anything_goes.cpp
$CXX -o build/anything_goes_probe.asi plugin/probe/anything_goes_probe.cpp
VERSION=$(sed -n 's/^const char kVersion\[\] = "\(.*\)";/\1/p' plugin/anything_goes.cpp)
cp build/anything_goes.asi build/package/plugins/
cp scripts/anything_goes.luau build/package/scripts/
cp README.md build/package/AnythingGoes-README.md
cat LICENSE third_party/vise/LICENSE > build/package/AnythingGoes-LICENSE.txt
(cd build/package && rm -f ../AnythingGoes-$VERSION.zip && python3 -m zipfile -c ../AnythingGoes-$VERSION.zip plugins scripts AnythingGoes-README.md AnythingGoes-LICENSE.txt)
echo "built build/AnythingGoes-$VERSION.zip"
