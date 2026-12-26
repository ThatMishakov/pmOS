return Tool {
    name = "limine",
    version = "12.10.0",
    revision = 1,
    source = Source {
        name = "limine",
        Archive("https://github.com/Limine-Bootloader/Limine/releases/download/v12.10.0/limine-12.10.0.tar.gz", "89d043166c34dcf764171f2563a3820e836206f9696bfb01fee540efba4f6c81"),
    },
    dependencies = { "clang", "lld", "llvm", "nasm", "build-essential", "mtools", "pkg-config", "curl", "ca-certificates" },
    configure = [=[
X86_FLAGS="--enable-bios \
            --enable-bios-cd \
            --enable-bios-pxe \
            --enable-uefi-ia32 \
"

# CFLAGS="$HOST_CFLAGS" \
# CXXFLAGS="$HOST_CXXFLAGS" \
# LDFLAGS="$HOST_LDFLAGS -static" \
"${SOURCE_DIR}"/configure \
--prefix="${PREFIX}" \
--enable-uefi-cd \
--enable-uefi-x86-64 \
--enable-uefi-aarch64 \
--enable-uefi-loongarch64 \
--enable-uefi-riscv64 \
$X86_FLAGS
    ]=],
    build = [=[
make -j${PARALLELISM}
    ]=],
    install = [=[
DESTDIR="${INSTALL_DIR}" make install


    ]=],
}
