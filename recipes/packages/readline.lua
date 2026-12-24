return function(c)
    return Package {
        name = "readline",
        version = "8.3",
        revision = 2,
        source = c.source("readline"),
        dependencies = { "build-essential", RequirePackage("ncurses"), RequirePackage("mlibc"), Cxx(), Toolchain() },
        runtime_dependencies = { RequirePackage("ncurses"), RequirePackage("mlibc"), Cxx() },
        configure = c.script([=[
AR="${TOOLS_PREFIX}-ar" \
RANLIB="${TOOLS_PREFIX}-ranlib" \
NM="${TOOLS_PREFIX}-nm" \
STRIP="${TOOLS_PREFIX}-strip" \
CC="${C_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR}" \
CXX="${CXX_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR}" \
CPP="${C_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR} -E" \
CPPFLAGS="-D_GNU_SOURCE" \
${SOURCE_DIR}/configure --build=$(uname -m)-pc-linux-gnu --host=$PMOS_ARCH-pmos --prefix=${PREFIX} --with-curses
        ]=]),
        build = c.script([=[
make -j${PARALLELISM}
        ]=]),
        install = c.script([=[
make install DESTDIR="${INSTALL_DIR}"
        ]=]),
    }
end
