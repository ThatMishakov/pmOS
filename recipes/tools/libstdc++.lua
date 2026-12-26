return Tool {
    name = "libstdc++",
    version = "16",
    revision = 1,
    source = RequireSource("gcc"),
    dependencies = flatten_deps({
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
        RequirePackage("mlibc"),
        Toolchain(),
    }),
    env = { PMOS_ARCH = arch },
    configure = [=[
multilib=
if [ "${PMOS_ARCH}" = "m68k" ]; then
multilib=--disable-multilib
fi
${SOURCE_DIR}/configure --target=${PMOS_ARCH}-pmos --with-sysroot="${SYSROOT_DIR}" --prefix=${PREFIX} --with-toolexeclibdir=/usr/lib --enable-languages=c,c++ --enable-shared --with-pic ${multilib}
    ]=],
    build = [=[
make -j ${PARALLELISM} all-target-libstdc++-v3 all-target-libatomic
    ]=],
    install = [=[
make DESTDIR="${INSTALL_DIR}" install-target-libstdc++-v3 install-target-libatomic
    ]=],
}
