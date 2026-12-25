return BasePackage {
        name = "coreutils",
        version = "9.12",
        revision = 1,
        source = Source {
                name = "coreutils",
                dependencies = { "autoconf", "automake" },
                prepare = [[AUTOPOINT=true autoreconf -f]],
                Archive("https://ftpmirror.gnu.org/coreutils/coreutils-9.12.tar.xz", "a480198559733e9b3da999e90543ac6f888a2caa544d8d664c5a1f17e528e210"),
                patches = { "recipes/coreutils/patches/0001-build-aux-config.sub-add-pmos.patch", "recipes/coreutils/patches/0002-m4-mountlist-m4-add-pmos-dummy.patch", "recipes/coreutils/patches/0003-src-stat.c-pmos-statvfs-no-type.patch", "recipes/coreutils/patches/0004-lib-getlocalename_l-unsafe-pmos.patch" },
        },
        dependencies = { "build-essential", "perl", "texinfo", RequirePackage("mlibc"), Cxx(), Toolchain() },
        runtime_dependencies = { RequirePackage("mlibc"), Cxx() },
        configure = [=[
# Coreutils generates some files in its source tree even for an out-of-tree build.
rm -rf coreutils-source
cp -rp "${SOURCE_DIR}"/. coreutils-source
AR="${TOOLS_PREFIX}-ar" \
RANLIB="${TOOLS_PREFIX}-ranlib" \
NM="${TOOLS_PREFIX}-nm" \
STRIP="${TOOLS_PREFIX}-strip" \
CC="${C_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR}" \
CXX="${CXX_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR}" \
CPP="${C_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR} -E" \
"${BUILD_DIR}/coreutils-source/configure" --build=$(uname -m)-pc-linux-gnu --host=$PMOS_ARCH-pmos --prefix=${PREFIX}
        ]=],
        build = [=[
make -j ${PARALLELISM}
        ]=],
        install = [=[
make install DESTDIR=${INSTALL_DIR}
        ]=],
}
