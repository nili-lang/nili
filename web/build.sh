#!/bin/sh
# makes build/web/nili.wasm, the compiler for the browser, with build/nili. build/web/nili-native is the same
# compiler for this machine, it makes the .wasm of the other
set -e
nili=${1:-build/nili}
rm -rf build/web/src
mkdir -p build/web/runtime
cp -r src build/web/src
cp web/llvm.nili build/web/src/codegen/llvm.nili
cp web/host.nili web/program.nili build/web/src/link/
# web/llvm.nili makes one module and is for one thread, so nothing is cut into parts
sed 's/^SPLIT_FROM = .*/SPLIT_FROM = 1 << 60;/' src/codegen/split.nili > build/web/src/codegen/split.nili
rm -f build/web/src/link/linux.nili build/web/src/link/macos.nili build/web/src/link/windows.nili build/web/src/link/lld.nili \
    build/web/src/link/host_*.nili build/web/src/link/no_xml.nili
# the compiler takes the runtime of linux where it doesn't know the os
cat web/os.nili web/libc.nili > build/web/runtime/linux.nili
# web/libc.nili has these itself
for f in core os; do
    grep -vE '^extern func (malloc|realloc|free|calloc|memcmp)\(' runtime/$f.nili > build/web/runtime/$f.nili
done
{ echo "pub BUILD = \"web\";"
  sh runtime/text.sh runtime_source build/web/runtime/*.nili
  sh runtime/text.sh std_source std/*.nili
  sh runtime/text.sh doc_source docs/llms.txt skills/nili/SKILL.md; } > build/web/src/codegen/runtime_text.nili
"$nili" build build/web/src/main.nili -o build/web/nili-native
[ "$2" = native ] && exit
env -u HOME -u XDG_CACHE_HOME build/web/nili-native build build/web/src/main.nili -o build/web/nili.wasm -O1
cp web/nili.mjs build/web/nili.mjs
ls -l build/web/nili.wasm
