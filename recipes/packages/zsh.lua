return BasePackage {
        name = "zsh",
        version = "5.9.2",
        revision = 2,
        source = Source {
            name = "zsh",
            Archive("https://www.zsh.org/pub/zsh-5.9.2.tar.xz", "36fa734374b44783582cec09bcd67822e2f992c779ec1624ab5596df078d2f81"),
            patches = { "recipes/patches/zsh/0001-config.sub-add-pmos-support.patch", "recipes/patches/zsh/0002-configure-pmos-shared-libs.patch" },
        },
        dependencies = { "build-essential", RequirePackage("ncurses"), RequirePackage("mlibc"), Cxx(), Toolchain() },
        runtime_dependencies = { RequirePackage("ncurses"), RequirePackage("mlibc"), Cxx() },
        configure = [=[
CC="${C_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR}" \
CXX="${CXX_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR}" \
CPP="${C_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR} -E" \
CPPFLAGS="-D_GNU_SOURCE" \
${SOURCE_DIR}/configure --build=$(uname -m)-pc-linux-gnu --host=$PMOS_ARCH-pmos --prefix=${PREFIX} --bindir=/bin
]=],
        build = [=[
make -j ${PARALLELISM}
]=],
        install = [=[
make install DESTDIR=${INSTALL_DIR}

mkdir -p ${INSTALL_DIR}${PREFIX}/bin
pushd ${INSTALL_DIR}${PREFIX}/bin
ln -sv /bin/zsh zsh
popd
]=],
}
