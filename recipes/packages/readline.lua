return BasePackage {
        name = "readline",
        version = "8.3",
        revision = 2,
        source = Source {
            name = "readline",
            Archive("https://ftpmirror.gnu.org/gnu/readline/readline-8.3.tar.gz", "fe5383204467828cd495ee8d1d3c037a7eba1389c22bc6a041f627976f9061cc"),
            patches = { "recipes/patches/readline/0001-support-config.sub-add-pmos.patch", "recipes/patches/readline/0002-shobj-conf-pmos-shared.patch", "recipes/patches/readline/0003-shlib-install-pmos-symlinks.patch" },
        },
        dependencies = { "build-essential", RequirePackage("ncurses"), RequirePackage("mlibc"), Cxx(), Toolchain() },
        runtime_dependencies = { RequirePackage("ncurses"), RequirePackage("mlibc"), Cxx() },
        configure = [=[
AR="${TOOLS_PREFIX}-ar" \
RANLIB="${TOOLS_PREFIX}-ranlib" \
NM="${TOOLS_PREFIX}-nm" \
STRIP="${TOOLS_PREFIX}-strip" \
CC="${C_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR}" \
CXX="${CXX_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR}" \
CPP="${C_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR} -E" \
CPPFLAGS="-D_GNU_SOURCE" \
${SOURCE_DIR}/configure --build=$(uname -m)-pc-linux-gnu --host=$PMOS_ARCH-pmos --prefix=${PREFIX} --with-curses
        ]=],
        build = [=[
make -j${PARALLELISM}
        ]=],
        install = [=[
make install DESTDIR="${INSTALL_DIR}"
        ]=],
}
