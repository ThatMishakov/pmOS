return Tool {
    name = "gcc",
    version = "16",
    revision = 1,
    source = RequireSource("gcc"),
    dependencies = {
        "gcc",
        "build-essential",
        "pkg-config",
        "libgmp-dev",
        "libmpfr-dev",
        "libmpc-dev",
        "flex",
        "texinfo",
        "bison",
        "libisl-dev",
        "gettext",
        RequirePackage("mlibc-headers"),
        RequireTool("binutils"),
    },
    env = { PMOS_ARCH = arch },
    configure = [=[
# Each build directory supplies libc for one architecture.
${SOURCE_DIR}/configure --target=${PMOS_ARCH}-pmos --with-sysroot="${SYSROOT_DIR}" --with-gxx-include-dir="${SYSROOT_DIR}/usr/include/c++" --enable-languages=c,c++ --disable-multilib --disable-plugin
    ]=],
    build = [=[
make -j ${PARALLELISM} all-gcc all-target-libgcc
    ]=],
    install = [=[
make DESTDIR="${INSTALL_DIR}" install-gcc install-target-libgcc
    ]=],
}
