return BasePackage {
    name = "mlibc-headers",
    version = "0.0.1",
    revision = 1,
    source = RequireSource("mlibc"),
    dependencies = { "meson", "ninja-build", "pkg-config", "clang", "lld", "llvm" },
    configure = [=[
C_COMPILER=clang
CXX_COMPILER=clang++
TOOLS_PREFIX=llvm
MESON_TARGET_ARGS="'--target=${PMOS_ARCH}-unknown-pmos', "
meson_configure \
-Dheaders_only=true
    ]=],
    build = [=[
ninja -j${PARALLELISM}
    ]=],
    install = [=[
DESTDIR="${INSTALL_DIR}" ninja install
    ]=],
}
