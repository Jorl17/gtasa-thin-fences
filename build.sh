#!/bin/sh
# Builds AppRecipes.ThinFences.asi and its tests. The compilers of llvm-mingw must be in PATH.
set -e
cd "$(dirname "$0")"
i686-w64-mingw32-clang -O2 -Wall -Wextra -Werror -shared -static -s -o AppRecipes.ThinFences.asi thin_fences.c
i686-w64-mingw32-clang -O1 -Wall -Wextra -Wno-unused-function -static -o test_thin_fences.exe test_thin_fences.c
i686-w64-mingw32-clang -O2 -Wall -Wextra -Wno-unused-function -static -Wl,--image-base=0x20000000,--no-dynamicbase -o test_ceilings.exe test_ceilings.c
