return Tool {
    name = "clang",
    version = "23.1.2",
    revision = 1,
    source = RequireSource("clang"),
    dependencies = {
        "ninja-build", "cmake", "gcc", "lld", "python3", "build-essential",
        "libzstd-dev", "zlib1g-dev",
    },
    configure = [[
cmake -S "${SOURCE_DIR}/llvm" -G Ninja \
-DCMAKE_BUILD_TYPE=Release \
-DLLVM_ENABLE_PROJECTS="clang;lld" \
-DLLVM_TARGETS_TO_BUILD="X86;RISCV;LoongArch;AArch64" \
-DLLVM_EXPERIMENTAL_TARGETS_TO_BUILD=M68k \
-DCMAKE_INSTALL_PREFIX="${PREFIX}" \
-DCLANG_DEFAULT_CXX_STDLIB=libc++ \
-DCLANG_DEFAULT_LINKER=lld \
-DLLVM_USE_LINKER=lld \
-DLLVM_PARALLEL_LINK_JOBS=2 \
-DLLVM_BUILD_LLVM_DYLIB=ON \
-DLLVM_LINK_LLVM_DYLIB=ON \
-DLLVM_BUILD_UTILS=OFF \
-DLLVM_INCLUDE_TESTS=OFF \
-DLLVM_INCLUDE_BENCHMARKS=OFF \
-DLLVM_INCLUDE_EXAMPLES=OFF \
-DLLVM_INCLUDE_DOCS=OFF \
-DLLVM_ENABLE_BINDINGS=OFF \
-DLLVM_ENABLE_LIBXML2=OFF \
-DLLVM_ENABLE_Z3_SOLVER=OFF \
-DCLANG_INCLUDE_TESTS=OFF \
-DCLANG_INCLUDE_DOCS=OFF \
-DCLANG_ENABLE_STATIC_ANALYZER=OFF \
-DCLANG_ENABLE_OBJC_REWRITER=OFF \
-DLLVM_DISTRIBUTION_COMPONENTS="LLVM;clang-cpp;clang;clang-resource-headers;lld;llvm-ar;llvm-ranlib;llvm-nm;llvm-objcopy;llvm-strip;llvm-objdump;llvm-readobj;llvm-readelf;llvm-size;llvm-strings;llvm-symbolizer"
    ]],
    build = [[
ninja -j "${PARALLELISM}" distribution
    ]],
    install = [[
DESTDIR="${INSTALL_DIR}" ninja install-distribution-stripped
    ]],
}
