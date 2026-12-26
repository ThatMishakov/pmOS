return Tool {
    name = "clang",
    version = "23.1.2",
    revision = 1,
    source = RequireSource("clang"),
    dependencies = {
        "ninja-build", "cmake", "gcc", "lld", "python3", "build-essential",
        "libedit-dev", "libzstd-dev", "zlib1g-dev",
    },
    configure = [[
cmake -S "${SOURCE_DIR}/llvm" -G Ninja \
-DCMAKE_BUILD_TYPE=Release \
-DLLVM_ENABLE_PROJECTS="clang;lld;lldb" \
-DLLVM_TARGETS_TO_BUILD="X86;RISCV;LoongArch;AArch64" \
-DLLVM_EXPERIMENTAL_TARGETS_TO_BUILD=M68k \
-DCMAKE_INSTALL_PREFIX="${PREFIX}" \
-DCLANG_DEFAULT_CXX_STDLIB=libc++ \
-DCLANG_DEFAULT_LINKER=lld
    ]],
    build = [[
ninja -j "${PARALLELISM}"
    ]],
    install = [[
DESTDIR="${INSTALL_DIR}" ninja install
    ]],
}
