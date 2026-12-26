return Tool {
    name = "binutils",
    version = "2.47",
    revision = 1,
    source = Source {
        name = "binutils",
        Git("https://gitlab.com/mishakov/binutils-gdb-pmos.git", "f10f0b9d76933b662ec66ae33422160c649acc38"),
    },
    dependencies = {
        "gcc",
        "build-essential",
        "pkg-config",
        "libreadline-dev",
        "texinfo",
        "file",
        "libgmp-dev",
        "bison",
        "flex",
        "m4",
        "libmpfr-dev",
    },
    env = { PMOS_ARCH = arch },
    configure = [=[
${SOURCE_DIR}/configure --target=${PMOS_ARCH}-pmos --with-sysroot=${SYSROOT_DIR} --disable-werror 
    ]=],
    build = [=[
make -j ${PARALLELISM}
    ]=],
    install = [=[
make install DESTDIR="${INSTALL_DIR}"
    ]=],
}
