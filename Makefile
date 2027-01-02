
LLVM_CONFIG = llvm-config
# linux, macos, or windows in an msys2 clang64 shell
WINDOWS = $(filter Windows_NT,$(OS))
MACOS = $(filter Darwin,$(shell uname -s))
EXE = $(if $(WINDOWS),.exe)
# make LLVM_LINK=--link-static gives a compiler that runs without libLLVM installed.
# --as-needed (-dead_strip_dylibs on macos) drops system libs llvm lists but never uses, like z3. windows links everything in, so nili.exe
# only needs windows itself. llvm is c++, macos and msys2 use libc++
LLVM_LINK =
LLVM_STATIC = $(filter --link-static,$(LLVM_LINK))
AS_NEEDED = -Wl,--as-needed
DEAD_STRIP = -Wl,-dead_strip_dylibs
STATIC_FLAGS = $(if $(MACOS),$(DEAD_STRIP),$(if $(WINDOWS),-static,$(AS_NEEDED)))
CXX_LIB = $(if $(MACOS)$(WINDOWS),-lc++,-lstdc++)
# msys2's llvm-config names import libraries like -lzstd.dll, which would keep the dll even with -static.
# macos has no -static, a release passes ZSTD=/path/to/libzstd.a so it does not need homebrew
ZSTD = -lzstd
# lld links the programs nili builds, those for the other systems too
# homebrew keeps lld apart from llvm, so there it is given
LLD_DIR = $(shell $(LLVM_CONFIG) --libdir)
LLD_LIBS = -L$(LLD_DIR) -llldELF -llldCOFF -llldMachO -llldCommon $(if $(LLVM_STATIC)$(MACOS),,-lz -lzstd)
LLVM_PARTS = core target native passes analysis x86 aarch64 riscv lto dtlto option bitreader bitwriter objcarcopts textapi libdriver windowsdriver windowsmanifest debuginfopdb debuginfodwarf demangle
LLVM_LIBS = $(LLD_LIBS) $(if $(LLVM_STATIC),$(STATIC_FLAGS)) \
	$(patsubst -lzstd,$(ZSTD),$(filter-out -lPolly%,$(patsubst -l%.dll,-l%,$(shell $(LLVM_CONFIG) $(LLVM_LINK) --ldflags --system-libs --libs $(LLVM_PARTS))))) \
	$(CXX_LIB)
LLVM_BIN = $(shell $(LLVM_CONFIG) --bindir)
# on windows the compiler gets the manifest that makes it use utf-8
WINDRES = windres
WIN_RES = $(if $(WINDOWS),build/nili.res.o)

# the compiler is written in nili, so a nili that already runs builds it. boot.sh fetches a released one, or
# make NILI=/path/to/nili uses another. that one builds stage1, and stage1 builds build/nili
NILI = build/boot/nili$(EXE)
STAGE1 = build/nili-stage1$(EXE)
TARGET = build/nili$(EXE)
# the runtime nili puts into each program and std, as nili strings
RUNTIME_TEXT = src/codegen/runtime_text.nili
# what the linkers need of this os
LINK_HOST = src/link/host.nili
LINK_OS = $(if $(WINDOWS),windows,$(if $(MACOS),macos,linux))
COMPILER_SRC = $(sort $(filter-out $(RUNTIME_TEXT) $(LINK_HOST),$(shell find src -name '*.nili')))
NILI_SRC = $(COMPILER_SRC) $(RUNTIME_TEXT) $(LINK_HOST) src/debug/views.py src/pages/style.css src/pages/find.js src/link/names.txt
# nili drives llvm through its c api
NILI_LIBS = $(LLVM_LIBS) $(WIN_RES)
TOOLCHAIN = build/toolchain.conf

all: $(TARGET)

# Record effective inputs, not invocation time: a no-op make must not relink the compiler.
quote = '$(subst ','"'"',$(1))'

$(TOOLCHAIN): force-toolchain
	@mkdir -p build
	@set -e; \
	  version=$$($(LLVM_CONFIG) --version); \
	  bindir=$$($(LLVM_CONFIG) --bindir); \
	  targets=$$($(LLVM_CONFIG) --targets-built); \
	  $(LLVM_CONFIG) $(LLVM_LINK) --ldflags --system-libs --libs $(LLVM_PARTS) >/dev/null; \
	  printf '%s\n' \
	    $(call quote,config=$(LLVM_CONFIG)) "version=$$version" "bindir=$$bindir" "targets=$$targets" \
	    $(call quote,link=$(LLVM_LINK)) $(call quote,libs=$(strip $(NILI_LIBS))) \
	    $(call quote,host=$(LINK_OS)) $(call quote,boot=$(NILI)) \
	    $(call quote,windres=$(if $(WIN_RES),$(WINDRES))) > "$@.tmp"; \
	  if cmp -s "$@.tmp" "$@"; then rm -f "$@.tmp"; else mv -f "$@.tmp" "$@"; fi

build/boot/nili$(EXE): boot.sh
	sh boot.sh
	touch $@

$(STAGE1): $(NILI) $(NILI_SRC) $(WIN_RES) $(TOOLCHAIN)
	$(NILI) build src/main.nili -o $(STAGE1) -O0 $(NILI_LIBS)

$(TARGET): $(STAGE1)
	./$(STAGE1) build src/main.nili -o $(TARGET) $(NILI_LIBS)

build/nili.res.o: win/nili.rc win/nili.manifest $(TOOLCHAIN)
	mkdir -p build
	$(WINDRES) --include-dir win win/nili.rc -O coff -o build/nili.res.o

STD_SRC = $(sort $(wildcard std/*.nili))
RUNTIME_SRC = $(sort $(wildcard runtime/*.nili))

# BUILD tells compilers apart, so one never links a runtime another one left in the cache
$(RUNTIME_TEXT): $(COMPILER_SRC) src/debug/views.py src/pages/style.css src/pages/find.js src/link/names.txt $(RUNTIME_SRC) $(STD_SRC) docs/llms.txt skills/nili/SKILL.md runtime/text.sh
	{ echo '// made by make from runtime/ and std/, edit those instead'; \
	  echo "pub BUILD = \"$$(cat $(COMPILER_SRC) src/debug/views.py src/pages/style.css src/pages/find.js src/link/names.txt | cksum)\";"; \
	  sh runtime/text.sh runtime_source $(RUNTIME_SRC); \
	  sh runtime/text.sh std_source $(STD_SRC); \
	  sh runtime/text.sh doc_source docs/llms.txt skills/nili/SKILL.md; } > $(RUNTIME_TEXT)

# lld starts every cpu llvm knows, and llvm its plugin polly. nili has no use for those, so they get empty functions
# and stay out of a static build
$(LINK_HOST): src/link/host_$(LINK_OS).nili src/link/no_xml.nili $(TOOLCHAIN)
	{ cat src/link/host_$(LINK_OS).nili $(if $(LLVM_STATIC)$(WINDOWS),src/link/no_xml.nili); \
	  for t in $(filter-out X86 AArch64 RISCV,$(shell $(LLVM_CONFIG) --targets-built)); do \
	      for part in TargetInfo Target TargetMC AsmParser AsmPrinter; do \
	          echo "extern func LLVMInitialize$$t$$part() { }"; \
	      done; \
	  done; \
	  echo 'extern func _Z18getPollyPluginInfov() { }'; } > $(LINK_HOST)

test: $(TARGET)
	sh tests/golden.sh $(TARGET)
	sh tests/run.sh $(TARGET)
	sh tests/errors.sh $(TARGET)
	sh tests/tools.sh $(TARGET)
	sh tests/caps_startup.sh $(TARGET)
	sh tests/cli_dispatch.sh $(TARGET)
	sh tests/pkg_identity.sh $(TARGET)
	sh tests/link.sh $(TARGET)
	sh tests/cross.sh $(TARGET)
	sh tests/library.sh $(TARGET)
	sh tests/pages.sh $(TARGET)
	python3 tests/cabi.py $(TARGET)
	sh tests/bind.sh $(TARGET)
	sh tests/parts.sh $(TARGET)
	sh tests/records.sh $(TARGET)
	sh tests/replay_threads.sh $(TARGET)
	sh tests/thread_attrs.sh $(TARGET)
	sh tests/process_argv.sh $(TARGET)
	sh tests/fuzz.sh $(TARGET)
ifneq ($(LINK_OS),windows)
	python3 tests/term.py $(TARGET)
else
	python3 tests/conpty.py $(TARGET)
endif
	python3 tests/dap.py $(TARGET)
ifeq ($(LINK_OS),linux)
	sh tests/fuzz_watchdog.sh $(TARGET)
	python3 tests/grammar.py $(TARGET)
	python3 tests/mcp.py $(TARGET)
	python3 tests/scale.py $(TARGET)
endif
	sh tests/book.sh $(TARGET)
	NM=$(LLVM_BIN)/llvm-nm READELF=$(LLVM_BIN)/llvm-readelf sh tests/freestanding.sh $(TARGET)
	STRIP=$(LLVM_BIN)/llvm-strip sh tests/bootstrap.sh $(TARGET) $(NILI_LIBS)

# before a release, with the very compiler that is released
exam: $(TARGET)
	sh tests/exam.sh $(TARGET) $(NILI_LIBS)

# the compiler for the browser, build/web/nili.wasm. the tests need node
web: $(TARGET)
	sh web/build.sh $(TARGET)
	sh web/test.sh
	node web/same.mjs

# build/boot stays, so a build after this needs no network
clean:
	rm -f $(STAGE1) $(TARGET) $(RUNTIME_TEXT) $(LINK_HOST) $(WIN_RES) $(TOOLCHAIN)

.PHONY: all test exam web clean force-toolchain
