return function(c)
    return Package {
        name = "lisp",
        version = "0",
        revision = 1,
        source = c.source("lisp"),
        dependencies = c.deps {
            "build-essential",
            c.pkg("mlibc-headers"),
            c.pkg("kernel"),
            c.tool("binutils"),
            c.tool("gcc"),
        },
        build = c.script([=[
cp -r "${SOURCE_DIR}/." .
echo 'LOADER_CXX_FLAGS += -DNPL_INITRD_CMDLINE=\"initrd\"' >> loader/Makefile
make -j"${PARALLELISM}" \
    KERNEL_BLOB="${SYSROOT_DIR}/boot/kernel" \
    X_CXX_BIN="${PMOS_ARCH}-pmos-g++" \
    X_AS_BIN="${PMOS_ARCH}-pmos-as" \
    X_LD_BIN="${PMOS_ARCH}-pmos-ld" \
        ]=]),
        install = c.script([=[
mkdir -p "${INSTALL_DIR}/images"
cp loader/build/loader-m68k.elf "${INSTALL_DIR}/images/"
        ]=]),
    }
end