return BasePackage {
    name = "bash",
    version = "5.3",
    revision = 1,
    source = Source {
        name = "bash",
        Archive("https://ftpmirror.gnu.org/gnu/bash/bash-5.3.tar.gz", "0d5cd86965f869a26cf64f4b71be7b96f90a3ba8b3d74e27e8e9d9d5550f31ba"),
        patches = { "recipes/patches/bash/0001-support-config.sub-add-pmos.patch" },
    },
    dependencies = { "build-essential", RequirePackage("readline"), RequirePackage("mlibc"), Cxx(), Toolchain() },
    runtime_dependencies = { RequirePackage("readline"), RequirePackage("mlibc"), Cxx() },
    configure = [=[
AR="${TOOLS_PREFIX}-ar" \
RANLIB="${TOOLS_PREFIX}-ranlib" \
NM="${TOOLS_PREFIX}-nm" \
STRIP="${TOOLS_PREFIX}-strip" \
CC="${C_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR}" \
CXX="${CXX_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR}" \
CPP="${C_COMPILER} ${COMPILER_TARGET_FLAGS} --sysroot=${SYSROOT_DIR} -E" \
CPPFLAGS="-D_GNU_SOURCE" \
CC_FOR_BUILD=gcc \
CFLAGS_FOR_BUILD="-std=gnu17 -g" \
bash_cv_getcwd_malloc=yes \
${SOURCE_DIR}/configure --build=$(uname -m)-pc-linux-gnu --host=$PMOS_ARCH-pmos --prefix=${PREFIX} --without-bash-malloc --with-installed-readline
]=],
    build = [=[
make -j ${PARALLELISM}
]=],
    install = [=[
make install DESTDIR=${INSTALL_DIR}

mkdir -p ${INSTALL_DIR}/bin
pushd ${INSTALL_DIR}/bin
ln -sv ${PREFIX}/bin/bash sh
ln -sv ${PREFIX}/bin/bash bash
popd
    ]=],
}
