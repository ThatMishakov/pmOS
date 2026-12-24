return Package {
    name = "libstdc++",
    version = "16",
    revision = 1,
    source = RequirePackage("gcc").source,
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
        RequirePackage("mlibc"),
        Toolchain(),
    },
    runtime_dependencies = { RequirePackage("mlibc-headers"), RequirePackage("mlibc") },
    configure = [=[
# Each build directory supplies libc for one architecture.
${SOURCE_DIR}/configure --target=${PMOS_ARCH}-pmos --with-sysroot="${SYSROOT_DIR}" --prefix=${PREFIX} --with-toolexeclibdir=/usr/lib --with-gxx-include-dir=/usr/include/c++ --enable-languages=c,c++ --enable-shared --with-pic --disable-multilib
    ]=],
    build = [=[
make -j ${PARALLELISM} all-target-libstdc++-v3 all-target-libatomic
    ]=],
    install = [=[
make DESTDIR="${INSTALL_DIR}" gxx_include_dir="${PREFIX}/include/c++" \
install-target-libstdc++-v3 install-target-libatomic
    ]=],
}
