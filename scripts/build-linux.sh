#!/bin/sh
set -eu
src=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$src"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DLSB_REQUIRE_GUI=ON -DBUILD_TESTING=ON
cmake --build build --parallel 4
(cd build && ctest --output-on-failure)
./build/LSB-Inator-CLI selftest
printf '%s\n' 'Можно запустить ./build/LSB-Inator'
