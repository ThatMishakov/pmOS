return BasePackage {
    name = "lisp",
    version = "0",
    revision = 1,
    source = Source {
        name = "lisp",
        Git("https://github.com/DeanoBurrito/lisp.git", "7e8fea6e07e86ec27032ccfc0d26177bf4fb0c93"),
        dependencies = { "build-essential", "curl", "ca-certificates" },
        prepare = [[make -C "${SOURCE_DIR}" bootstrap]],
    },
    dependencies = {
        "build-essential",
        RequirePackage("mlibc-headers"),
        RequirePackage("kernel"),
        RequireTool("binutils"),
        RequireTool("gcc"),
    },
    build = [=[
cp -r "${SOURCE_DIR}/." .
echo 'LOADER_CXX_FLAGS += -DNPL_INITRD_CMDLINE=\"initrd\"' >> loader/Makefile
make -j"${PARALLELISM}" \
KERNEL_BLOB="${SYSROOT_DIR}/boot/kernel" \
X_CXX_BIN="${PMOS_ARCH}-pmos-g++" \
X_AS_BIN="${PMOS_ARCH}-pmos-as" \
X_LD_BIN="${PMOS_ARCH}-pmos-ld" \
    ]=],
    install = [=[
mkdir -p "${INSTALL_DIR}/images"
cp loader/build/loader-m68k.elf "${INSTALL_DIR}/images/"
    ]=],
}
