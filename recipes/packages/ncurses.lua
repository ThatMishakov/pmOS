return BasePackage {
        name = "ncurses",
        version = "6.5",
        revision = 1,
        source = Source {
            name = "ncurses",
            Archive("https://invisible-island.net/archives/ncurses/ncurses-6.5.tar.gz", "136d91bc269a9a5785e5f9e980bc76ab57428f604ce3e5a5a90cebc767971cc6"),
            patches = { "recipes/ncurses/patches/0001-config.sub-add-pmos-support.patch", "recipes/ncurses/patches/0002-configure-pmos-shared-libs.patch" },
        },
        dependencies = { "build-essential", RequirePackage("mlibc"), Cxx(), Toolchain() },
        runtime_dependencies = { RequirePackage("mlibc"), Cxx() },
        configure = [=[
AR="${TOOLS_PREFIX}-ar" \
RANLIB="${TOOLS_PREFIX}-ranlib" \
NM="${TOOLS_PREFIX}-nm" \
STRIP="${TOOLS_PREFIX}-strip" \
CC="${C_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR}" \
CXX="${CXX_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR}" \
CPP="${C_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR} -E" \
CPPFLAGS="-D_GNU_SOURCE" \
${SOURCE_DIR}/configure --build=$(uname -m)-pc-linux-gnu --host=$PMOS_ARCH-pmos --prefix=${PREFIX} --with-shared --without-normal --with-termlib --enable-pc-files --enable-widec \
	--with-build-cc=gcc \
	--with-build-cpp='gcc -E'
        ]=],
        build = [=[
make -j${PARALLELISM}
        ]=],
        install = [=[
# ncurses hardcodes a bare `install -s` (INSTALL_OPT_S), which would strip the
# x86_64 target binaries with the host's native strip and fail on non-x86_64
# hosts. Point install at the cross strip so the binaries are still stripped.
make install DESTDIR="${INSTALL_DIR}" INSTALL_PROG="\$(INSTALL) -s --strip-program=${TOOLS_PREFIX}-strip"

echo "INPUT(-lncursesw)" > ${INSTALL_DIR}${PREFIX}/lib/libncurses.so
echo "INPUT(-ltinfow)" > ${INSTALL_DIR}${PREFIX}/lib/libtinfo.so
echo "INPUT(-lmenuw)" > ${INSTALL_DIR}${PREFIX}/lib/libmenu.so
echo "INPUT(-lformw)" > ${INSTALL_DIR}${PREFIX}/lib/libform.so
echo "INPUT(-lpanelw)" > ${INSTALL_DIR}${PREFIX}/lib/libpanel.so
echo "INPUT(-lncursesw)" > ${INSTALL_DIR}${PREFIX}/lib/libcursesw.so
cp ${INSTALL_DIR}${PREFIX}/lib/libncurses.so ${INSTALL_DIR}${PREFIX}/lib/libcurses.so
        ]=],
}
