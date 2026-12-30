cd "$(dirname "$0")/.."; CC=${CC:-x86_64-w64-mingw32-gcc}; command -v "$CC" >/dev/null 2>&1 || CC=gcc; mkdir -p build; F="-std=gnu11 -O1 -g -municode -static -Wno-all"; D="-Dmalloc=gmalloc -Dfree=gfree -Dcalloc=gcalloc -Drealloc=grealloc -D_strdup=gstrdup"
for f in util settings gfx library scan; do "$CC" $F -include stdlib.h -include string.h -include malloc.h $D -c src/$f.c -o build/z_$f.o || exit 1; done
"$CC" $F -mconsole test/fuzz.c build/z_*.o -o build/fuzz.exe -lgdi32 -lole32 -loleaut32 -luuid -lwindowscodecs -lshell32 -lusp10
